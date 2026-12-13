// Regression reproducer for labwc issue #3824 / PR #3825.
//
// Creates an ext-session-lock-v1 lock, maps a lock surface, and destroys it
// in the SAME flush as the map commit.  labwc schedules update_focus() via
// wl_event_loop_add_idle() from the surface map handler; the idle callback
// runs at the start of the next dispatch, by which time output->surface is
// already NULL -> NULL deref in update_focus().
//
// case A: ack + map commit + destroy lock surface   (the PR's fix target)
// case B: ack + map commit + unlock_and_destroy     (possible UAF, not fixed)
//
// exit 0 = compositor survived, 2 = compositor died (crash), 3 = setup error

#define _GNU_SOURCE
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <wayland-client.h>

#include "ext-session-lock-v1-client-protocol.h"

static struct wl_display *display;
static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct wl_output *output;
static struct ext_session_lock_manager_v1 *lock_mgr;

static int have_locked;
static int have_finished;
static int have_configure;
static uint32_t conf_serial, conf_w, conf_h;

static void
lock_locked(void *data, struct ext_session_lock_v1 *lock)
{
	have_locked = 1;
}

static void
lock_finished(void *data, struct ext_session_lock_v1 *lock)
{
	have_finished = 1;
}

static const struct ext_session_lock_v1_listener lock_listener = {
	.locked = lock_locked,
	.finished = lock_finished,
};

static void
surface_configure(void *data, struct ext_session_lock_surface_v1 *surface,
		uint32_t serial, uint32_t width, uint32_t height)
{
	conf_serial = serial;
	conf_w = width ? width : 1;
	conf_h = height ? height : 1;
	have_configure = 1;
}

static const struct ext_session_lock_surface_v1_listener surface_listener = {
	.configure = surface_configure,
};

static void
registry_global(void *data, struct wl_registry *registry, uint32_t name,
		const char *interface, uint32_t version)
{
	if (!strcmp(interface, wl_compositor_interface.name)) {
		compositor = wl_registry_bind(registry, name,
			&wl_compositor_interface, 4);
	} else if (!strcmp(interface, wl_shm_interface.name)) {
		shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (!strcmp(interface, wl_output_interface.name)) {
		if (!output) {
			output = wl_registry_bind(registry, name,
				&wl_output_interface, 3);
		}
	} else if (!strcmp(interface,
			ext_session_lock_manager_v1_interface.name)) {
		lock_mgr = wl_registry_bind(registry, name,
			&ext_session_lock_manager_v1_interface, 1);
	}
}

static void
registry_global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
}

static const struct wl_registry_listener registry_listener = {
	.global = registry_global,
	.global_remove = registry_global_remove,
};

static struct wl_buffer *
make_buffer(int width, int height)
{
	int stride = width * 4;
	int size = stride * height;
	int fd = syscall(SYS_memfd_create, "locktest", MFD_CLOEXEC);
	if (fd < 0) {
		return NULL;
	}
	if (ftruncate(fd, size) < 0) {
		close(fd);
		return NULL;
	}
	void *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (data == MAP_FAILED) {
		close(fd);
		return NULL;
	}
	memset(data, 0x20, size);
	munmap(data, size);

	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0,
		width, height, stride, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return buffer;
}

int
main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "A";
	int case_b = !strcmp(mode, "B");
	int probe = !strcmp(mode, "probe");

	display = wl_display_connect(NULL);
	if (!display) {
		fprintf(stderr, "locktest: cannot connect\n");
		return 3;
	}

	if (probe) {
		int ok = wl_display_roundtrip(display) >= 0;
		wl_display_disconnect(display);
		return ok ? 0 : 2;
	}

	struct wl_registry *registry = wl_display_get_registry(display);
	wl_registry_add_listener(registry, &registry_listener, NULL);
	wl_display_roundtrip(display);
	wl_display_roundtrip(display);

	if (!compositor || !shm || !output || !lock_mgr) {
		fprintf(stderr, "locktest: missing globals "
			"(compositor=%p shm=%p output=%p lock_mgr=%p)\n",
			(void *)compositor, (void *)shm,
			(void *)output, (void *)lock_mgr);
		return 3;
	}

	struct ext_session_lock_v1 *lock =
		ext_session_lock_manager_v1_lock(lock_mgr);
	ext_session_lock_v1_add_listener(lock, &lock_listener, NULL);

	while (!have_locked && !have_finished) {
		if (wl_display_roundtrip(display) < 0) {
			fprintf(stderr, "locktest: died waiting for locked\n");
			return 2;
		}
	}
	if (!have_locked) {
		fprintf(stderr, "locktest: lock refused\n");
		return 3;
	}

	struct wl_surface *surface = wl_compositor_create_surface(compositor);
	struct ext_session_lock_surface_v1 *ls =
		ext_session_lock_v1_get_lock_surface(lock, surface, output);
	ext_session_lock_surface_v1_add_listener(ls, &surface_listener, NULL);

	while (!have_configure) {
		if (wl_display_roundtrip(display) < 0) {
			fprintf(stderr, "locktest: died waiting for configure\n");
			return 2;
		}
	}

	struct wl_buffer *buffer = make_buffer(conf_w, conf_h);
	if (!buffer) {
		fprintf(stderr, "locktest: buffer failed\n");
		return 3;
	}

	/*
	 * Single flush: ack, attach+commit (-> map -> idle scheduled),
	 * then destroy the lock surface / unlock.  The compositor reads all
	 * of it in one dispatch batch.
	 */
	ext_session_lock_surface_v1_ack_configure(ls, conf_serial);
	wl_surface_attach(surface, buffer, 0, 0);
	wl_surface_commit(surface);
	if (case_b) {
		ext_session_lock_v1_unlock_and_destroy(lock);
	} else {
		ext_session_lock_surface_v1_destroy(ls);
	}
	if (wl_display_flush(display) < 0) {
		fprintf(stderr, "locktest: flush failed\n");
		return 2;
	}

	/* Let the compositor run the pending idle callback. */
	usleep(300 * 1000);

	if (wl_display_roundtrip(display) < 0) {
		printf("CRASH\n");
		return 2;
	}

	if (!case_b) {
		ext_session_lock_v1_unlock_and_destroy(lock);
		wl_display_flush(display);
		usleep(100 * 1000);
		wl_display_roundtrip(display);
	}

	printf("OK\n");
	wl_display_disconnect(display);
	return 0;
}
