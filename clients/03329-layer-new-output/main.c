#include <gtk/gtk.h>
#include <gtk-layer-shell.h>

void create_layer_window(GdkMonitor *monitor)
{
	GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);

	gtk_layer_init_for_window(GTK_WINDOW(window));
	gtk_layer_set_monitor(GTK_WINDOW(window), monitor);
	gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
	gtk_layer_set_layer(GTK_WINDOW(window), GTK_LAYER_SHELL_LAYER_TOP);

	GtkWidget *label = gtk_label_new("Test");
	gtk_container_add(GTK_CONTAINER(window), label);

	gtk_widget_show_all(window);
}

static void on_monitor_add(GdkDisplay *display, GdkMonitor *monitor, gpointer user_data)
{
	create_layer_window(monitor);
}

int main(int argc, char **argv)
{
	gtk_init(&argc, &argv);
	GdkDisplay *display = gdk_display_get_default();

	/*
	 * Unless this signal is responded to, the layer-shell-surfaces will
	 * not re-appear after TTY switch
	 */
	g_signal_connect(display, "monitor-added", G_CALLBACK(on_monitor_add), NULL);

	int nr_monitors = gdk_display_get_n_monitors(display);
	for (int i = 0; i < nr_monitors; ++i) {
		GdkMonitor *monitor = gdk_display_get_monitor(display, i);
		create_layer_window(monitor);
	}
	gtk_main();
	return EXIT_SUCCESS;
}
