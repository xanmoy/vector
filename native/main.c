#include <adwaita.h>
#include <vte/vte.h>

static VteTerminal *active(AdwTabView *view) {
    AdwTabPage *page = adw_tab_view_get_selected_page(view);
    return page ? VTE_TERMINAL(adw_tab_page_get_child(page)) : NULL;
}
static void exited(VteTerminal *term, gint status, AdwTabView *view) {
    (void)status;
    AdwTabPage *page = adw_tab_view_get_page(view, GTK_WIDGET(term));
    if (page) adw_tab_view_close_page(view, page);
}
static void spawned(VteTerminal *term, GPid pid, GError *error, gpointer data) {
    (void)pid; (void)data;
    if (error) {
        gchar *message = g_strdup_printf("Shell startup failed: %s\r\n", error->message);
        vte_terminal_feed(term, message, -1);
        g_free(message);
    }
}
static void context_menu(GtkGestureClick *gesture, gint n, gdouble x, gdouble y, gpointer data) {
    (void)n;
    GtkWidget *term = GTK_WIDGET(data);
    GtkWidget *popover = gtk_widget_get_first_child(term);
    (void)popover;
    GMenu *menu = g_menu_new();
    g_menu_append(menu, "Copy", "win.copy");
    g_menu_append(menu, "Paste", "win.paste");
    g_menu_append(menu, "New Tab", "win.new-tab");
    GtkWidget *popup = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
    g_object_unref(menu);
    gtk_widget_set_parent(popup, term);
    GdkRectangle rect = {(int)x, (int)y, 1, 1};
    gtk_popover_set_pointing_to(GTK_POPOVER(popup), &rect);
    g_signal_connect_swapped(popup, "closed", G_CALLBACK(gtk_widget_unparent), popup);
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    gtk_popover_popup(GTK_POPOVER(popup));
}
static void title_changed(VteTerminal *term, AdwTabView *view) {
    AdwTabPage *page = adw_tab_view_get_page(view, GTK_WIDGET(term));
    const gchar *title = vte_terminal_get_window_title(term);
    if (page) adw_tab_page_set_title(page, title && *title ? title : "Terminal");
}
static void new_tab(AdwTabView *view) {
    VteTerminal *term = VTE_TERMINAL(vte_terminal_new());
    vte_terminal_set_scrollback_lines(term, 10000);
    gtk_widget_add_css_class(GTK_WIDGET(term), "vector-terminal");
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 3);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    g_signal_connect(click, "pressed", G_CALLBACK(context_menu), term);
    gtk_widget_add_controller(GTK_WIDGET(term), GTK_EVENT_CONTROLLER(click));
    vte_terminal_set_mouse_autohide(term, TRUE);
    vte_terminal_set_font_scale(term, 1.0);
    GdkRGBA fg, bg;
    gdk_rgba_parse(&fg, "#e6e6e6");
    gdk_rgba_parse(&bg, "#1c1c1e");
    vte_terminal_set_colors(term, &fg, &bg, NULL, 0);
    PangoFontDescription *font = pango_font_description_from_string("Monospace 12");
    vte_terminal_set_font(term, font);
    pango_font_description_free(font);
    AdwTabPage *page = adw_tab_view_append(view, GTK_WIDGET(term));
    adw_tab_page_set_title(page, "Terminal");
    adw_tab_view_set_selected_page(view, page);
    g_signal_connect(term, "window-title-changed", G_CALLBACK(title_changed), view);
    g_signal_connect(term, "child-exited", G_CALLBACK(exited), view);
    const gchar *shell = g_getenv("SHELL");
    gchar *argv[] = {(gchar *)(shell && *shell ? shell : "/bin/sh"), NULL};
    vte_terminal_spawn_async(term, VTE_PTY_DEFAULT, g_get_home_dir(), argv,
        NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, -1, NULL, spawned, NULL);
    gtk_widget_grab_focus(GTK_WIDGET(term));
}
static void action(GSimpleAction *a, GVariant *parameter, gpointer data) {
    (void)parameter;
    AdwTabView *view = ADW_TAB_VIEW(data);
    const gchar *name = g_action_get_name(G_ACTION(a));
    VteTerminal *term = active(view);
    if (g_str_equal(name, "new-tab")) { new_tab(view); return; }
    if (!term) return;
    if (g_str_equal(name, "copy")) vte_terminal_copy_clipboard_format(term, VTE_FORMAT_TEXT);
    else if (g_str_equal(name, "paste")) vte_terminal_paste_clipboard(term);
    else if (g_str_equal(name, "close-tab")) adw_tab_view_close_page(view, adw_tab_view_get_selected_page(view));
    else if (g_str_equal(name, "zoom-in")) vte_terminal_set_font_scale(term, MIN(3.0, vte_terminal_get_font_scale(term)+0.1));
    else if (g_str_equal(name, "zoom-out")) vte_terminal_set_font_scale(term, MAX(0.5, vte_terminal_get_font_scale(term)-0.1));
    else if (g_str_equal(name, "zoom-reset")) vte_terminal_set_font_scale(term, 1.0);
}
static void add_action(GtkApplication *app, GtkWindow *win, AdwTabView *view, const gchar *name, const gchar *shortcut) {
    GSimpleAction *a = g_simple_action_new(name, NULL);
    g_signal_connect(a, "activate", G_CALLBACK(action), view);
    g_action_map_add_action(G_ACTION_MAP(win), G_ACTION(a));
    g_object_unref(a);
    gchar *full = g_strdup_printf("win.%s", name);
    const gchar *accels[] = {shortcut, NULL};
    gtk_application_set_accels_for_action(app, full, accels);
    g_free(full);
}
static void close_window(GtkButton *button, GtkWindow *win) { (void)button; gtk_window_close(win); }
static void minimize_window(GtkButton *button, GtkWindow *win) { (void)button; gtk_window_minimize(win); }
static void maximize_window(GtkButton *button, GtkWindow *win) {
    (void)button;
    if (gtk_window_is_maximized(win)) gtk_window_unmaximize(win); else gtk_window_maximize(win);
}
static void activate(GtkApplication *app, gpointer data) {
    (void)data;
    GtkWidget *win = adw_application_window_new(app);
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css,
        ".vector-terminal { padding: 12px; }"
        ".vector-header { min-height: 36px; padding: 0 8px; background: #303034; color: #eeeeef; }"
        ".vector-header button { min-height: 24px; min-width: 24px; padding: 2px; }"
        ".traffic { min-width: 12px; min-height: 12px; padding: 0; margin: 0 3px; border-radius: 999px; border: none; box-shadow: none; }"
        ".traffic.close { background: #ff5f57; }"
        ".traffic.minimize { background: #febc2e; }"
        ".traffic.maximize { background: #28c840; }");
    gtk_style_context_add_provider_for_display(gtk_widget_get_display(win), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
    gtk_window_set_title(GTK_WINDOW(win), "Vector");
    gtk_window_set_default_size(GTK_WINDOW(win), 1000, 650);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *header = adw_header_bar_new();
    gtk_widget_add_css_class(header, "vector-header");
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
    GtkWidget *traffic = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    const char *classes[] = {"close", "minimize", "maximize"};
    const char *labels[] = {"Close window", "Minimize window", "Maximize or restore window"};
    GCallback callbacks[] = {G_CALLBACK(close_window), G_CALLBACK(minimize_window), G_CALLBACK(maximize_window)};
    for (int i = 0; i < 3; i++) {
        GtkWidget *b = gtk_button_new();
        gtk_widget_add_css_class(b, "traffic");
        gtk_widget_add_css_class(b, classes[i]);
        gtk_widget_set_tooltip_text(b, labels[i]);
        gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, labels[i], -1);
        g_signal_connect(b, "clicked", callbacks[i], win);
        gtk_box_append(GTK_BOX(traffic), b);
    }
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), traffic);
    GtkWidget *view = GTK_WIDGET(adw_tab_view_new());
    GtkWidget *bar = GTK_WIDGET(adw_tab_bar_new());
    adw_tab_bar_set_autohide(ADW_TAB_BAR(bar), TRUE);
    adw_tab_bar_set_view(ADW_TAB_BAR(bar), ADW_TAB_VIEW(view));
    adw_tab_bar_set_expand_tabs(ADW_TAB_BAR(bar), FALSE);
    GtkWidget *button = gtk_button_new_from_icon_name("list-add-symbolic");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), "win.new-tab");
    gtk_widget_set_tooltip_text(button, "New tab");
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), button);
    GMenu *menu = g_menu_new();
    g_menu_append(menu, "New Tab", "win.new-tab");
    g_menu_append(menu, "Copy", "win.copy");
    g_menu_append(menu, "Paste", "win.paste");
    g_menu_append(menu, "Close Tab", "win.close-tab");
    GtkWidget *menu_button = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(menu_button), "open-menu-symbolic");
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(menu_button), G_MENU_MODEL(menu));
    g_object_unref(menu);
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), menu_button);
    gtk_box_append(GTK_BOX(box), header);
    gtk_box_append(GTK_BOX(box), bar);
    gtk_widget_set_vexpand(view, TRUE);
    gtk_box_append(GTK_BOX(box), view);
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(win), box);
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "new-tab", "<Ctrl><Shift>t");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "close-tab", "<Ctrl><Shift>w");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "copy", "<Ctrl><Shift>c");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "paste", "<Ctrl><Shift>v");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "zoom-in", "<Ctrl>plus");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "zoom-out", "<Ctrl>minus");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "zoom-reset", "<Ctrl>0");
    new_tab(ADW_TAB_VIEW(view));
    gtk_window_present(GTK_WINDOW(win));
}
int main(int argc, char **argv) {
    AdwApplication *app = adw_application_new("dev.xanmoy.Vector", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
