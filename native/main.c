#include <adwaita.h>
#include <vte/vte.h>
/* PCRE2_MULTILINE, required by VTE search. */
#define VECTOR_SEARCH_MULTILINE 0x00000400u

static void search_changed(GtkSearchEntry *entry, AdwTabView *view);

static VteTerminal *active(AdwTabView *view) {
    AdwTabPage *page = adw_tab_view_get_selected_page(view);
    return page ? g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "terminal") : NULL;
}
static void exited(VteTerminal *term, gint status, AdwTabView *view) {
    (void)status;
    GtkWidget *session = gtk_widget_get_parent(GTK_WIDGET(term));
    if (!session || !gtk_widget_is_ancestor(session, GTK_WIDGET(view))) return;
    AdwTabPage *page = adw_tab_view_get_page(view, session);
    if (page) {
        g_object_set_data(G_OBJECT(session), "shell-exited", GINT_TO_POINTER(1));
        if (!g_object_get_data(G_OBJECT(session), "close-pending"))
            adw_tab_view_close_page(view, page);
    }
}
static void cancel_startup(GtkWidget *session) {
    GCancellable *pending = g_object_get_data(G_OBJECT(session), "vector-spawn-cancellable");
    if (pending) g_cancellable_cancel(pending);
}
/* Confirm explicit closure of live sessions, but never prompt on normal shell exit. */
static void close_tab_response(AdwMessageDialog *dialog, const gchar *response, gpointer data) {
    (void)dialog;
    AdwTabPage *page = ADW_TAB_PAGE(data);
    AdwTabView *view = g_object_get_data(G_OBJECT(dialog), "vector-close-view");
    GtkWidget *session = adw_tab_page_get_child(page);
    g_object_set_data(G_OBJECT(session), "close-pending", NULL);
    if (gtk_widget_is_ancestor(session, GTK_WIDGET(view))) {
        gboolean close = g_str_equal(response, "close") ||
            g_object_get_data(G_OBJECT(session), "shell-exited") != NULL;
        if (close) cancel_startup(session);
        adw_tab_view_close_page_finish(view, page, close);
    }
}
static gboolean confirm_close_tab(AdwTabView *view, AdwTabPage *page, gpointer data) {
    (void)data;
    if (!g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "terminal") ||
        g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "shell-exited")) {
        adw_tab_view_close_page_finish(view, page, TRUE);
        return TRUE;
    }
    g_object_set_data(G_OBJECT(adw_tab_page_get_child(page)), "close-pending", GINT_TO_POINTER(1));
    GtkWindow *parent = GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(view)));
    AdwMessageDialog *dialog = ADW_MESSAGE_DIALOG(adw_message_dialog_new(parent,
        "Close terminal tab?", "Closing this tab may terminate its shell and running commands."));
    adw_message_dialog_add_responses(dialog, "cancel", "Cancel", "close", "Close Tab", NULL);
    adw_message_dialog_set_response_appearance(dialog, "close", ADW_RESPONSE_DESTRUCTIVE);
    adw_message_dialog_set_default_response(dialog, "cancel");
    adw_message_dialog_set_close_response(dialog, "cancel");
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(dialog), TRUE);
    g_object_set_data_full(G_OBJECT(dialog), "vector-close-view", g_object_ref(view), g_object_unref);
    g_object_set_data_full(G_OBJECT(dialog), "vector-close-page", g_object_ref(page), g_object_unref);
    g_signal_connect(dialog, "response", G_CALLBACK(close_tab_response), page);
    gtk_window_present(GTK_WINDOW(dialog));
    return TRUE;
}
/* Window-manager close requests must not bypass live-session protection. */
static void close_window_response(AdwMessageDialog *dialog, const gchar *response, GtkWindow *win) {
    (void)dialog;
    g_object_set_data(G_OBJECT(win), "vector-window-close-pending", NULL);
    if (g_str_equal(response, "close")) {
        AdwTabView *view = g_object_get_data(G_OBJECT(win), "vector-tab-view");
        for (int i = 0; i < adw_tab_view_get_n_pages(view); i++)
            cancel_startup(adw_tab_page_get_child(adw_tab_view_get_nth_page(view, i)));
        gtk_window_destroy(win);
    }
}
static gboolean confirm_close_window(GtkWindow *win, AdwTabView *view) {
    gboolean live = FALSE;
    for (int i = 0; i < adw_tab_view_get_n_pages(view); i++) {
        AdwTabPage *page = adw_tab_view_get_nth_page(view, i);
        if (g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "terminal") &&
            !g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "shell-exited")) {
            live = TRUE;
            break;
        }
    }
    if (!live) return FALSE;
    if (g_object_get_data(G_OBJECT(win), "vector-window-close-pending")) return TRUE;
    g_object_set_data(G_OBJECT(win), "vector-window-close-pending", GINT_TO_POINTER(1));
    AdwMessageDialog *dialog = ADW_MESSAGE_DIALOG(adw_message_dialog_new(win,
        "Close terminal window?", "Closing this window may terminate all its shells and running commands."));
    adw_message_dialog_add_responses(dialog, "cancel", "Cancel", "close", "Close Window", NULL);
    adw_message_dialog_set_response_appearance(dialog, "close", ADW_RESPONSE_DESTRUCTIVE);
    adw_message_dialog_set_default_response(dialog, "cancel");
    adw_message_dialog_set_close_response(dialog, "cancel");
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(dialog), TRUE);
    g_signal_connect_object(dialog, "response", G_CALLBACK(close_window_response), win, 0);
    gtk_window_present(GTK_WINDOW(dialog));
    return TRUE;
}
static void pages_changed(AdwTabView *view, GParamSpec *pspec, GtkWindow *win) {
    (void)pspec;
    if (adw_tab_view_get_n_pages(view) == 0) gtk_window_close(win);
}
static void free_last_terminal(gpointer data) {
    GWeakRef *ref = data;
    g_weak_ref_clear(ref);
    g_free(ref);
}
static void selected_changed(AdwTabView *view, GParamSpec *pspec, gpointer data) {
    (void)pspec; (void)data;
    VteTerminal *term = active(view);
    if (term) {
        GWeakRef *last = g_object_get_data(G_OBJECT(view), "vector-last-terminal");
        if (!last) {
            last = g_new0(GWeakRef, 1);
            g_weak_ref_init(last, NULL);
            g_object_set_data_full(G_OBJECT(view), "vector-last-terminal", last, free_last_terminal);
        }
        g_weak_ref_set(last, G_OBJECT(adw_tab_view_get_selected_page(view)));
    }
    GtkSearchBar *bar = g_object_get_data(G_OBJECT(view), "search-bar");
    GtkSearchEntry *entry = g_object_get_data(G_OBJECT(view), "search-entry");
    if (!term && bar) gtk_search_bar_set_search_mode(bar, FALSE);
    if (term && bar && entry && gtk_search_bar_get_search_mode(bar)) {
        search_changed(entry, view);
        gtk_widget_grab_focus(GTK_WIDGET(entry));
    } else if (term) gtk_widget_grab_focus(GTK_WIDGET(term));
}
static void spawned(VteTerminal *term, GPid pid, GError *error, gpointer data) {
    (void)pid; (void)data;
    if (term) {
        GtkWidget *session = gtk_widget_get_parent(GTK_WIDGET(term));
        if (session) g_object_set_data(G_OBJECT(session), "vector-spawn-cancellable", NULL);
    }
    if (error && term) {
        if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) return;
        GtkWidget *session = gtk_widget_get_parent(GTK_WIDGET(term));
        if (session)
            g_object_set_data(G_OBJECT(session), "shell-exited", GINT_TO_POINTER(1));
        gchar *message = g_strdup_printf("Shell startup failed: %s\r\nClose this tab and open a new session to retry.\r\n", error->message);
        vte_terminal_feed(term, message, -1);
        g_free(message);
    }
}
#if !VTE_CHECK_VERSION(0, 76, 0)
static void context_menu(GtkGestureClick *gesture, gint n, gdouble x, gdouble y, gpointer data) {
    (void)n;
    GtkWidget *term = GTK_WIDGET(data);

    GMenu *menu = g_menu_new();
    g_menu_append(menu, "Copy", "win.copy");
    g_menu_append(menu, "Paste", "win.paste");
    g_menu_append(menu, "Select All", "win.select-all");
    g_menu_append(menu, "Find", "win.find");
    g_menu_append(menu, "New Tab", "win.new-tab");
    g_menu_append(menu, "Preferences", "win.preferences");
    GtkWidget *popup = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
    g_object_unref(menu);
    gtk_widget_set_parent(popup, term);
    GdkRectangle rect = {(int)x, (int)y, 1, 1};
    gtk_popover_set_pointing_to(GTK_POPOVER(popup), &rect);
    g_signal_connect_swapped(popup, "closed", G_CALLBACK(gtk_widget_unparent), popup);
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    gtk_popover_popup(GTK_POPOVER(popup));
}
#endif
static void title_changed(VteTerminal *term, AdwTabView *view) {
    GtkWidget *session = gtk_widget_get_parent(GTK_WIDGET(term));
    if (!session || !gtk_widget_is_ancestor(session, GTK_WIDGET(view))) return;
    AdwTabPage *page = adw_tab_view_get_page(view, session);
    const gchar *title = vte_terminal_get_window_title(term);
    if (page) adw_tab_page_set_title(page, title && *title ? title : "Terminal");
}
static GKeyFile *load_preferences(void) {
    GKeyFile *key = g_key_file_new();
    gchar *path = g_build_filename(g_get_user_config_dir(), "vector", "preferences.ini", NULL);
    g_key_file_load_from_file(key, path, G_KEY_FILE_NONE, NULL);
    g_free(path);
    return key;
}
static void apply_preferences_from_key(VteTerminal *term, GKeyFile *key) {
    gchar *font = g_key_file_get_string(key, "terminal", "font", NULL);
    PangoFontDescription *desc = pango_font_description_from_string(font && *font ? font : "Monospace 12");
    vte_terminal_set_font(term, desc);
    pango_font_description_free(desc);
    g_free(font);
    GError *error = NULL;
    gint lines = g_key_file_get_integer(key, "terminal", "scrollback", &error);
    vte_terminal_set_scrollback_lines(term, error ? 50000 : CLAMP(lines, 100, 200000));
    g_clear_error(&error);
    gchar *theme = g_key_file_get_string(key, "terminal", "theme", NULL);
    gboolean light = g_strcmp0(theme, "light") == 0;
    GdkRGBA fg, bg;
    gdk_rgba_parse(&fg, light ? "#242424" : "#e6e6e6");
    gdk_rgba_parse(&bg, light ? "#fafafa" : "#1c1c1e");
    vte_terminal_set_colors(term, &fg, &bg, NULL, 0);
    g_free(theme);
    gchar *cursor = g_key_file_get_string(key, "terminal", "cursor", NULL);
    vte_terminal_set_cursor_shape(term, g_strcmp0(cursor, "ibeam") == 0 ? VTE_CURSOR_SHAPE_IBEAM : g_strcmp0(cursor, "underline") == 0 ? VTE_CURSOR_SHAPE_UNDERLINE : VTE_CURSOR_SHAPE_BLOCK);
    g_free(cursor);
}
static void apply_interface_theme(GKeyFile *key) {
    gchar *theme = g_key_file_get_string(key, "terminal", "theme", NULL);
    adw_style_manager_set_color_scheme(adw_style_manager_get_default(),
        g_strcmp0(theme, "light") == 0 ? ADW_COLOR_SCHEME_FORCE_LIGHT : ADW_COLOR_SCHEME_FORCE_DARK);
    g_free(theme);
}
static void apply_preferences(VteTerminal *term) {
    GKeyFile *key = load_preferences();
    apply_preferences_from_key(term, key);
    g_key_file_unref(key);
}
static void save_preferences(GtkButton *button, GtkWidget *dialog) {
    (void)button;
    GtkFontButton *font = g_object_get_data(G_OBJECT(dialog), "font");
    GtkDropDown *theme = g_object_get_data(G_OBJECT(dialog), "theme");
    GtkSpinButton *lines = g_object_get_data(G_OBJECT(dialog), "lines");
    GtkDropDown *cursor = g_object_get_data(G_OBJECT(dialog), "cursor");
    GtkLabel *status = g_object_get_data(G_OBJECT(dialog), "status");
    GKeyFile *key = load_preferences();
    gchar *name = gtk_font_chooser_get_font(GTK_FONT_CHOOSER(font));
    g_key_file_set_string(key, "terminal", "font", name ? name : "Monospace 12");
    g_free(name);
    g_key_file_set_string(key, "terminal", "theme", gtk_drop_down_get_selected(theme) == 1 ? "light" : "dark");
    /* Commit pending typed text before reading the spin button value. */
    gtk_spin_button_update(lines);
    g_key_file_set_integer(key, "terminal", "scrollback", CLAMP(gtk_spin_button_get_value_as_int(lines), 100, 200000));
    guint shape = gtk_drop_down_get_selected(cursor);
    g_key_file_set_string(key, "terminal", "cursor", shape == 1 ? "ibeam" : shape == 2 ? "underline" : "block");
    gchar *dir = g_build_filename(g_get_user_config_dir(), "vector", NULL);
    gchar *path = g_build_filename(dir, "preferences.ini", NULL);
    GError *error = NULL;
    if (g_mkdir_with_parents(dir, 0700) != 0)
        gtk_label_set_text(status, "Could not create configuration directory.");
    else if (!g_key_file_save_to_file(key, path, &error))
        gtk_label_set_text(status, error->message);
    else {
        apply_interface_theme(key);
        GtkWindow *parent = GTK_WINDOW(gtk_widget_get_root(dialog));
        GtkApplication *app = gtk_window_get_application(parent);
        for (GList *item = gtk_application_get_windows(app); item; item = item->next) {
            AdwTabView *view = g_object_get_data(G_OBJECT(item->data), "vector-tab-view");
            if (!view) continue;
            for (int i = 0; i < adw_tab_view_get_n_pages(view); i++) {
                AdwTabPage *page = adw_tab_view_get_nth_page(view, i);
                VteTerminal *term = g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "terminal");
                if (term) apply_preferences_from_key(term, key);
            }
        }
        gtk_label_set_text(status, "Saved and applied to all terminal windows.");
    }
    g_clear_error(&error);
    g_free(path);
    g_free(dir);
    g_key_file_unref(key);
}
static void discard_settings(GtkButton *button, GtkWidget *layout) {
    (void)button;
    GtkWidget *ancestor = gtk_widget_get_ancestor(layout, ADW_TYPE_TAB_VIEW);
    if (ancestor) {
        AdwTabView *view = ADW_TAB_VIEW(ancestor);
        adw_tab_view_close_page(view, adw_tab_view_get_page(view, layout));
    }
}
static void settings_command(GtkButton *button, AdwTabView *view) {
    const gchar *name = g_object_get_data(G_OBJECT(button), "vector-command");
    if (!g_str_equal(name, "new-window") && !g_str_equal(name, "new-tab")) {
        GWeakRef *last = g_object_get_data(G_OBJECT(view), "vector-last-terminal");
        AdwTabPage *recent = last ? g_weak_ref_get(last) : NULL;
        AdwTabPage *target = NULL;
        for (int i = 0; i < adw_tab_view_get_n_pages(view); i++) {
            AdwTabPage *page = adw_tab_view_get_nth_page(view, i);
            if (!g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "terminal")) continue;
            if (g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "shell-exited")) continue;
            if (!target) target = page;
            if (page == recent) { target = page; break; }
        }
        /* Never redirect an input or destructive action to an unrelated shell. */
        gboolean requires_recent = g_str_equal(name, "paste") ||
                                   g_str_equal(name, "reset") ||
                                   g_str_equal(name, "close-tab");
        gboolean needs_selection = requires_recent && target && target != recent;
        if (needs_selection) target = NULL;
        if (target) adw_tab_view_set_selected_page(view, target);
        g_clear_object(&recent);
        if (!target) {
            GtkWidget *settings = gtk_widget_get_ancestor(GTK_WIDGET(button), ADW_TYPE_TAB_VIEW);
            if (settings) {
                AdwTabPage *selected = adw_tab_view_get_selected_page(view);
                GtkLabel *status = selected ? g_object_get_data(G_OBJECT(adw_tab_page_get_child(selected)), "status") : NULL;
                if (status) gtk_label_set_text(status, needs_selection ?
                    "The previous session has closed. Select the intended terminal before running this action." :
                    "No active terminal session. Open a new tab before running a session action.");
            }
            return;
        }
    }
    gchar *action = g_strdup_printf("win.%s", name);
    gtk_widget_activate_action(GTK_WIDGET(view), action, NULL);
    g_free(action);
}
static void preferences(AdwTabView *view) {
    for (int i = 0; i < adw_tab_view_get_n_pages(view); i++) {
        AdwTabPage *page = adw_tab_view_get_nth_page(view, i);
        if (g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "vector-settings")) {
            adw_tab_view_set_selected_page(view, page);
            return;
        }
    }
    GtkWidget *dialog = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    g_object_set_data(G_OBJECT(dialog), "vector-settings", GINT_TO_POINTER(1));
    g_object_set_data(G_OBJECT(dialog), "shell-exited", GINT_TO_POINTER(1));
    GKeyFile *key = load_preferences();
    gchar *name = g_key_file_get_string(key, "terminal", "font", NULL);
    GtkWidget *font = gtk_font_button_new_with_font(name && *name ? name : "Monospace 12");
    g_free(name);
    const gchar *themes[] = {"Dark", "Light", NULL};
    GtkWidget *theme = gtk_drop_down_new_from_strings(themes);
    gchar *value = g_key_file_get_string(key, "terminal", "theme", NULL);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(theme), g_strcmp0(value, "light") == 0 ? 1 : 0);
    g_free(value);
    GError *error = NULL;
    gint count = g_key_file_get_integer(key, "terminal", "scrollback", &error);
    GtkWidget *lines = gtk_spin_button_new_with_range(100, 200000, 100);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(lines), error ? 50000 : CLAMP(count, 100, 200000));
    g_clear_error(&error);
    const gchar *shapes[] = {"Block", "I-beam", "Underline", NULL};
    GtkWidget *cursor = gtk_drop_down_new_from_strings(shapes);
    gchar *shape = g_key_file_get_string(key, "terminal", "cursor", NULL);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(cursor), g_strcmp0(shape, "ibeam") == 0 ? 1 : g_strcmp0(shape, "underline") == 0 ? 2 : 0);
    g_free(shape);
    g_key_file_unref(key);
    GtkWidget *status = gtk_label_new("Changes apply to all terminal sessions when saved.");
    gtk_label_set_wrap(GTK_LABEL(status), TRUE);
    gtk_label_set_xalign(GTK_LABEL(status), 0);
    gtk_widget_add_css_class(status, "dim-label");
    gtk_widget_set_hexpand(status, TRUE);
    GtkWidget *save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(save, "suggested-action");
    GtkWidget *discard = gtk_button_new_with_label("Discard changes");
    g_signal_connect(discard, "clicked", G_CALLBACK(discard_settings), dialog);
    GtkWidget *stack = gtk_stack_new();
    g_object_set_data(G_OBJECT(dialog), "vector-settings-stack", stack);
    gtk_stack_set_hhomogeneous(GTK_STACK(stack), FALSE);
    gtk_widget_set_hexpand(stack, TRUE);
    gtk_widget_set_vexpand(stack, TRUE);
    GtkWidget *controls[] = {font, theme, cursor, lines};
    const gchar *labels[] = {"Terminal font", "Color theme", "Cursor shape", "Scrollback lines"};
    const gchar *details[] = {"Typeface and size used in terminal sessions.", "Appearance of the terminal and application.", "Shape of the active text cursor.", "Maximum number of historical lines retained per session."};
    for (guint page = 0; page < 2; page++) {
        GtkWidget *scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
        gtk_widget_set_margin_top(content, 24);
        gtk_widget_set_margin_bottom(content, 24);
        gtk_widget_set_margin_start(content, 24);
        gtk_widget_set_margin_end(content, 24);
        GtkWidget *heading = gtk_label_new(page == 0 ? "Appearance" : "Terminal history");
        gtk_widget_add_css_class(heading, "title-1");
        gtk_label_set_xalign(GTK_LABEL(heading), 0);
        gtk_box_append(GTK_BOX(content), heading);
        AdwPreferencesGroup *group = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        adw_preferences_group_set_title(group, page == 0 ? "Personalization" : "Scrollback");
        for (guint i = page == 0 ? 0 : 3; i < (page == 0 ? 3 : 4); i++) {
            AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), labels[i]);
            adw_action_row_set_subtitle(row, details[i]);
            gtk_widget_set_valign(controls[i], GTK_ALIGN_CENTER);
            gtk_accessible_update_property(GTK_ACCESSIBLE(controls[i]), GTK_ACCESSIBLE_PROPERTY_LABEL, labels[i], -1);
            adw_action_row_add_suffix(row, controls[i]);
            adw_preferences_group_add(group, GTK_WIDGET(row));
        }
        gtk_box_append(GTK_BOX(content), GTK_WIDGET(group));
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), content);
        gtk_stack_add_titled(GTK_STACK(stack), scroll, page == 0 ? "appearance" : "history", page == 0 ? "Appearance" : "Terminal history");
    }
    GtkWidget *commands = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_top(commands, 24);
    gtk_widget_set_margin_bottom(commands, 24);
    gtk_widget_set_margin_start(commands, 24);
    gtk_widget_set_margin_end(commands, 24);
    GtkWidget *heading = gtk_label_new("Terminal actions");
    gtk_widget_add_css_class(heading, "title-1");
    gtk_label_set_xalign(GTK_LABEL(heading), 0);
    gtk_box_append(GTK_BOX(commands), heading);
    GtkWidget *note = gtk_label_new("Session commands target the last active terminal. Select a terminal first if that session has closed.");
    gtk_label_set_wrap(GTK_LABEL(note), TRUE);
    gtk_label_set_xalign(GTK_LABEL(note), 0);
    gtk_box_append(GTK_BOX(commands), note);
    const gchar *items[][3] = {
        {"New Window","new-window","<Ctrl><Shift>n"},
        {"New Tab","new-tab","<Ctrl><Shift>t"},
        {"Previous Tab","previous-tab","<Ctrl>Page_Up"},
        {"Next Tab","next-tab","<Ctrl>Page_Down"},
        {"Close Tab","close-tab","<Ctrl><Shift>w"},
        {"Copy","copy","<Ctrl><Shift>c"},
        {"Paste","paste","<Ctrl><Shift>v"},
        {"Select All","select-all","<Ctrl><Shift>a"},
        {"Find","find","<Ctrl><Shift>f"},
        {"Zoom In","zoom-in","<Ctrl>plus"},
        {"Zoom Out","zoom-out","<Ctrl>minus"},
        {"Reset Zoom","zoom-reset","<Ctrl>0"},
        {"Reset Terminal","reset","<Ctrl><Shift>r"}
    };
    AdwPreferencesGroup *group = NULL;
    for (guint i = 0; i < G_N_ELEMENTS(items); i++) {
        if (i == 0 || i == 5 || i == 9) {
            group = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
            adw_preferences_group_set_title(group, i == 0 ? "Workspace" : i == 5 ? "Editing and search" : "Terminal display");
            gtk_box_append(GTK_BOX(commands), GTK_WIDGET(group));
        }
        AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), items[i][0]);
        GtkWidget *shortcut = gtk_shortcut_label_new(items[i][2]);
        gtk_widget_set_valign(shortcut, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(row, shortcut);
        GtkWidget *run = gtk_button_new_with_label("Run");
        gtk_widget_set_valign(run, GTK_ALIGN_CENTER);
        g_object_set_data(G_OBJECT(run), "vector-command", (gpointer)items[i][1]);
        g_signal_connect(run, "clicked", G_CALLBACK(settings_command), view);
        adw_action_row_add_suffix(row, run);
        adw_preferences_group_add(group, GTK_WIDGET(row));
    }
    GtkWidget *command_scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(command_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(command_scroll), commands);
    gtk_stack_add_titled(GTK_STACK(stack), command_scroll, "actions", "Actions & shortcuts");
    GtkWidget *sidebar = gtk_stack_sidebar_new();
    gtk_widget_add_css_class(sidebar, "vector-settings-sidebar");
    gtk_stack_sidebar_set_stack(GTK_STACK_SIDEBAR(sidebar), GTK_STACK(stack));
    gtk_widget_set_size_request(sidebar, 190, -1);
    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(body, TRUE);
    gtk_box_append(GTK_BOX(body), sidebar);
    gtk_box_append(GTK_BOX(body), gtk_separator_new(GTK_ORIENTATION_VERTICAL));
    gtk_box_append(GTK_BOX(body), stack);
    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(footer, 16);
    gtk_widget_set_margin_end(footer, 16);
    gtk_widget_set_margin_top(footer, 12);
    gtk_widget_set_margin_bottom(footer, 12);
    gtk_box_append(GTK_BOX(footer), status);
    gtk_box_append(GTK_BOX(footer), discard);
    gtk_box_append(GTK_BOX(footer), save);
    g_object_set_data(G_OBJECT(dialog), "font", font);
    g_object_set_data(G_OBJECT(dialog), "theme", theme);
    g_object_set_data(G_OBJECT(dialog), "lines", lines);
    g_object_set_data(G_OBJECT(dialog), "cursor", cursor);
    g_object_set_data(G_OBJECT(dialog), "status", status);
    g_signal_connect(save, "clicked", G_CALLBACK(save_preferences), dialog);
    gtk_box_append(GTK_BOX(dialog), body);
    gtk_box_append(GTK_BOX(dialog), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(dialog), footer);
    AdwTabPage *page = adw_tab_view_append(view, dialog);
    adw_tab_page_set_title(page, "Settings");
    GIcon *icon = g_themed_icon_new("preferences-system-symbolic");
    adw_tab_page_set_icon(page, icon);
    g_object_unref(icon);
    adw_tab_view_set_selected_page(view, page);
}
static void new_tab(AdwTabView *view) {
    VteTerminal *previous = active(view);
    gchar *directory = NULL;
    if (previous) {
        const gchar *uri = vte_terminal_get_current_directory_uri(previous);
        if (uri) {
            gchar *host = NULL;
            directory = g_filename_from_uri(uri, &host, NULL);
            if ((host && *host && !g_str_equal(host, "localhost") && !g_str_equal(host, g_get_host_name())) ||
                (directory && !g_file_test(directory, G_FILE_TEST_IS_DIR)))
                g_clear_pointer(&directory, g_free);
            g_free(host);
        }
    }
    VteTerminal *term = VTE_TERMINAL(vte_terminal_new());
    gtk_widget_add_css_class(GTK_WIDGET(term), "vector-terminal");
    GMenu *context = g_menu_new();
    g_menu_append(context, "Copy", "win.copy");
    g_menu_append(context, "Paste", "win.paste");
    g_menu_append(context, "Select All", "win.select-all");
    g_menu_append(context, "Find", "win.find");
    g_menu_append(context, "New Tab", "win.new-tab");
    g_menu_append(context, "Preferences", "win.preferences");
#if VTE_CHECK_VERSION(0, 76, 0)
    vte_terminal_set_context_menu_model(term, G_MENU_MODEL(context));
#else
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 3);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    g_signal_connect(click, "released", G_CALLBACK(context_menu), term);
    gtk_widget_add_controller(GTK_WIDGET(term), GTK_EVENT_CONTROLLER(click));
#endif
    g_object_unref(context);
    vte_terminal_set_mouse_autohide(term, TRUE);
    vte_terminal_set_scroll_on_output(term, FALSE);
    vte_terminal_set_scroll_on_keystroke(term, TRUE);
    vte_terminal_set_allow_hyperlink(term, TRUE);
    vte_terminal_set_font_scale(term, 1.0);
    apply_preferences(term);
    GtkWidget *session = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(session, "vector-history");
    gtk_widget_set_hexpand(GTK_WIDGET(term), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(term), TRUE);
    GtkAdjustment *adjustment = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(term));
    GtkWidget *scrollbar = gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL, adjustment);
    gtk_box_append(GTK_BOX(session), GTK_WIDGET(term));
    gtk_box_append(GTK_BOX(session), scrollbar);
    g_object_set_data(G_OBJECT(session), "terminal", term);
    AdwTabPage *page = adw_tab_view_append(view, session);
    adw_tab_page_set_title(page, "Terminal");
    adw_tab_view_set_selected_page(view, page);
    g_signal_connect_object(term, "window-title-changed", G_CALLBACK(title_changed), view, 0);
    g_signal_connect_object(term, "child-exited", G_CALLBACK(exited), view, 0);
    const gchar *shell = g_getenv("SHELL");
    gchar *login_shell = NULL;
    if (!shell || !g_path_is_absolute(shell) || !g_file_test(shell, G_FILE_TEST_IS_EXECUTABLE) || !g_file_test(shell, G_FILE_TEST_IS_REGULAR)) {
        login_shell = vte_get_user_shell();
        shell = login_shell;
    }
    if (!shell || !g_path_is_absolute(shell) || !g_file_test(shell, G_FILE_TEST_IS_EXECUTABLE) || !g_file_test(shell, G_FILE_TEST_IS_REGULAR))
        shell = "/bin/sh";
    gchar *argv[] = {(gchar *)shell, NULL};
    GCancellable *pending = g_cancellable_new();
    g_object_set_data_full(G_OBJECT(session), "vector-spawn-cancellable", pending, g_object_unref);
    vte_terminal_spawn_async(term, VTE_PTY_DEFAULT, directory ? directory : g_get_home_dir(), argv,
        NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, 30000, pending, spawned, NULL);
    g_free(login_shell);
    g_free(directory);
    gtk_widget_grab_focus(GTK_WIDGET(term));
}
static void search_feedback(AdwTabView *view, const gchar *message) {
    GtkLabel *label = g_object_get_data(G_OBJECT(view), "search-status");
    if (label) gtk_label_set_text(label, message);
}
static void search_changed(GtkSearchEntry *entry, AdwTabView *view) {
    VteTerminal *term = active(view);
    if (!term) return;
    const gchar *query = gtk_editable_get_text(GTK_EDITABLE(entry));
    if (!*query) {
        vte_terminal_search_set_regex(term, NULL, 0);
        search_feedback(view, "");
        return;
    }
    gchar *pattern = g_regex_escape_string(query, -1);
    GError *error = NULL;
    VteRegex *regex = vte_regex_new_for_search(pattern, -1, VECTOR_SEARCH_MULTILINE, &error);
    g_free(pattern);
    if (regex) {
        vte_terminal_search_set_regex(term, regex, 0);
        vte_regex_unref(regex);
        vte_terminal_search_set_wrap_around(term, TRUE);
        search_feedback(view, vte_terminal_search_find_previous(term) ? "" : "No matches");
    } else {
        vte_terminal_search_set_regex(term, NULL, 0);
        search_feedback(view, "Search unavailable");
    }
    g_clear_error(&error);
}
static void search_closed(GtkSearchBar *bar, GParamSpec *pspec, AdwTabView *view) {
    (void)pspec;
    if (gtk_search_bar_get_search_mode(bar)) return;
    for (int i = 0; i < adw_tab_view_get_n_pages(view); i++) {
        AdwTabPage *page = adw_tab_view_get_nth_page(view, i);
        VteTerminal *term = g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "terminal");
        if (term) vte_terminal_search_set_regex(term, NULL, 0);
    }
    GtkSearchEntry *entry = g_object_get_data(G_OBJECT(view), "search-entry");
    gtk_editable_set_text(GTK_EDITABLE(entry), "");
    search_feedback(view, "");
    VteTerminal *term = active(view);
    if (term) gtk_widget_grab_focus(GTK_WIDGET(term));
}
static void search_activate(GtkSearchEntry *entry, AdwTabView *view) {
    VteTerminal *term = active(view);
    if (term && *gtk_editable_get_text(GTK_EDITABLE(entry)))
        search_feedback(view, vte_terminal_search_find_next(term) ? "" : "No matches");
}
static void search_step(GtkButton *button, AdwTabView *view) {
    VteTerminal *term = active(view);
    if (!term) return;
    GtkSearchEntry *entry = g_object_get_data(G_OBJECT(view), "search-entry");
    if (!*gtk_editable_get_text(GTK_EDITABLE(entry))) return;
    gboolean found = g_object_get_data(G_OBJECT(button), "next")
        ? vte_terminal_search_find_next(term) : vte_terminal_search_find_previous(term);
    search_feedback(view, found ? "" : "No matches");
}
static void show_shortcuts(AdwTabView *view) {
    GtkWidget *window = adw_window_new();
    gtk_window_set_title(GTK_WINDOW(window), "Keyboard Shortcuts");
    gtk_window_set_transient_for(GTK_WINDOW(window), GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(view))));
    gtk_window_set_destroy_with_parent(GTK_WINDOW(window), TRUE);
    gtk_window_set_modal(GTK_WINDOW(window), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(window), 420, 480);
    GtkWidget *scroll = gtk_scrolled_window_new();
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 24);
    gtk_widget_set_margin_top(grid, 20);
    gtk_widget_set_margin_bottom(grid, 20);
    gtk_widget_set_margin_start(grid, 20);
    gtk_widget_set_margin_end(grid, 20);
    const gchar *items[][2] = {
        {"Preferences", "<Ctrl>comma"},
        {"New Window", "<Ctrl><Shift>n"},
        {"New Tab", "<Ctrl><Shift>t"},
        {"Close Tab", "<Ctrl><Shift>w"},
        {"Copy", "<Ctrl><Shift>c"},
        {"Paste", "<Ctrl><Shift>v"},
        {"Zoom In", "<Ctrl>plus"},
        {"Zoom Out", "<Ctrl>minus"},
        {"Reset Zoom", "<Ctrl>0"},
        {"Find", "<Ctrl><Shift>f"},
        {"Reset Terminal", "<Ctrl><Shift>r"},
        {"Select All", "<Ctrl><Shift>a"},
        {"Next Tab", "<Ctrl>Page_Down"},
        {"Previous Tab", "<Ctrl>Page_Up"},
        {"Keyboard Shortcuts", "<Ctrl><Shift>question"},
    };
    for (guint i = 0; i < G_N_ELEMENTS(items); i++) {
        GtkWidget *label = gtk_label_new(items[i][0]);
        gtk_label_set_xalign(GTK_LABEL(label), 0);
        gtk_widget_set_hexpand(label, TRUE);
        gtk_grid_attach(GTK_GRID(grid), label, 0, i, 1, 1);
        GtkWidget *shortcut = gtk_shortcut_label_new(items[i][1]);
        gtk_widget_set_halign(shortcut, GTK_ALIGN_END);
        gtk_grid_attach(GTK_GRID(grid), shortcut, 1, i, 1, 1);
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), grid);
    GtkWidget *layout = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(layout), adw_header_bar_new());
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(layout), scroll);
    adw_window_set_content(ADW_WINDOW(window), layout);
    gtk_window_present(GTK_WINDOW(window));
}
static void action(GSimpleAction *a, GVariant *parameter, gpointer data) {
    (void)parameter;
    AdwTabView *view = ADW_TAB_VIEW(data);
    const gchar *name = g_action_get_name(G_ACTION(a));
    VteTerminal *term = active(view);
    if (g_str_equal(name, "shortcuts")) { preferences(view); AdwTabPage *page = adw_tab_view_get_selected_page(view); GtkStack *stack = g_object_get_data(G_OBJECT(adw_tab_page_get_child(page)), "vector-settings-stack"); if (stack) gtk_stack_set_visible_child_name(stack, "actions"); return; }
    if (g_str_equal(name, "preferences")) { preferences(view); return; }
    if (g_str_equal(name, "new-tab")) { new_tab(view); return; }
    if (g_str_equal(name, "new-window")) {
        GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(view));
        GtkApplication *app = gtk_window_get_application(GTK_WINDOW(root));
        g_application_activate(G_APPLICATION(app));
        return;
    }
    if (g_str_equal(name, "find")) {
        if (!term) return;
        GtkSearchBar *bar = g_object_get_data(G_OBJECT(view), "search-bar");
        gtk_search_bar_set_search_mode(bar, TRUE);
        gtk_widget_grab_focus(g_object_get_data(G_OBJECT(view), "search-entry"));
        return;
    }
    if (g_str_equal(name, "next-tab")) { adw_tab_view_select_next_page(view); return; }
    if (g_str_equal(name, "previous-tab")) { adw_tab_view_select_previous_page(view); return; }
    if (g_str_equal(name, "close-tab")) { AdwTabPage *page = adw_tab_view_get_selected_page(view); if (page) adw_tab_view_close_page(view, page); return; }
    if (!term) return;
    if (g_str_equal(name, "copy")) {
        /* Preserve the existing clipboard when no terminal text is selected. */
        if (vte_terminal_get_has_selection(term))
            vte_terminal_copy_clipboard_format(term, VTE_FORMAT_TEXT);
    }
    else if (g_str_equal(name, "reset")) vte_terminal_reset(term, TRUE, FALSE);
    else if (g_str_equal(name, "select-all")) vte_terminal_select_all(term);
    else if (g_str_equal(name, "paste")) vte_terminal_paste_clipboard(term);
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
static void activate(GtkApplication *app, gpointer data) {
    (void)data;
    GKeyFile *initial_preferences = load_preferences();
    apply_interface_theme(initial_preferences);
    g_key_file_unref(initial_preferences);
    GtkWidget *win = adw_application_window_new(app);
    GtkCssProvider *css = g_object_get_data(G_OBJECT(app), "vector-css");
    if (!css) {
    css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css,
        ".vector-terminal { padding: 12px; }"
        ".vector-action-panel { background-color: @popover_bg_color; color: @popover_fg_color; border-radius: 10px; padding: 6px; min-width: 220px; box-shadow: 0 3px 12px alpha(black, 0.35); }"
        ".vector-header { min-height: 40px; padding: 0 6px; }"
        ".vector-history scrollbar { min-width: 8px; }"
        ".vector-settings-sidebar { padding: 8px; }");
    gtk_style_context_add_provider_for_display(gtk_widget_get_display(win), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_set_data_full(G_OBJECT(app), "vector-css", css, g_object_unref);
    }
    gtk_window_set_title(GTK_WINDOW(win), "Vector");
    gtk_window_set_default_size(GTK_WINDOW(win), 1000, 650);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *header = adw_header_bar_new();
    gtk_widget_add_css_class(header, "vector-header");
    GtkWidget *view = GTK_WIDGET(adw_tab_view_new());
    g_object_set_data(G_OBJECT(win), "vector-tab-view", view);
    GtkWidget *bar = GTK_WIDGET(adw_tab_bar_new());
    adw_tab_bar_set_autohide(ADW_TAB_BAR(bar), TRUE);
    adw_tab_bar_set_view(ADW_TAB_BAR(bar), ADW_TAB_VIEW(view));
    adw_tab_bar_set_expand_tabs(ADW_TAB_BAR(bar), FALSE);
    GtkWidget *button = gtk_button_new_from_icon_name("list-add-symbolic");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), "win.new-tab");
    gtk_widget_set_tooltip_text(button, "New tab (Ctrl+Shift+T)");
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, "New tab", -1);
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), button);
    GtkWidget *settings_button = gtk_button_new_from_icon_name("preferences-system-symbolic");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(settings_button), "win.preferences");
    gtk_widget_set_tooltip_text(settings_button, "Preferences (Ctrl+,)");
    gtk_accessible_update_property(GTK_ACCESSIBLE(settings_button), GTK_ACCESSIBLE_PROPERTY_LABEL, "Preferences", -1);
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), settings_button);
    GtkWidget *find_button = gtk_button_new_from_icon_name("system-search-symbolic");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(find_button), "win.find");
    gtk_widget_set_tooltip_text(find_button, "Find in terminal (Ctrl+Shift+F)");
    gtk_accessible_update_property(GTK_ACCESSIBLE(find_button), GTK_ACCESSIBLE_PROPERTY_LABEL, "Find in terminal", -1);
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), find_button);
    gtk_box_append(GTK_BOX(box), header);
    gtk_box_append(GTK_BOX(box), bar);
    GtkWidget *search = gtk_search_bar_new();
    GtkWidget *search_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *entry = gtk_search_entry_new();
    gtk_widget_set_hexpand(entry, TRUE);
    GtkWidget *prev = gtk_button_new_from_icon_name("go-up-symbolic");
    GtkWidget *next = gtk_button_new_from_icon_name("go-down-symbolic");
    gtk_widget_set_tooltip_text(prev, "Previous match");
    gtk_widget_set_tooltip_text(next, "Next match");
    g_object_set_data(G_OBJECT(next), "next", GINT_TO_POINTER(1));
    gtk_box_append(GTK_BOX(search_box), entry);
    gtk_box_append(GTK_BOX(search_box), prev);
    gtk_box_append(GTK_BOX(search_box), next);
    GtkWidget *search_status = gtk_label_new("");
    gtk_widget_add_css_class(search_status, "dim-label");
    gtk_box_append(GTK_BOX(search_box), search_status);
    g_object_set_data(G_OBJECT(view), "search-status", search_status);
    gtk_search_bar_set_child(GTK_SEARCH_BAR(search), search_box);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(search), GTK_EDITABLE(entry));
    gtk_search_bar_set_show_close_button(GTK_SEARCH_BAR(search), TRUE);
    g_object_set_data(G_OBJECT(view), "search-bar", search);
    g_object_set_data(G_OBJECT(view), "search-entry", entry);
    g_signal_connect(search, "notify::search-mode-enabled", G_CALLBACK(search_closed), view);
    g_signal_connect(entry, "activate", G_CALLBACK(search_activate), view);
    g_signal_connect(entry, "search-changed", G_CALLBACK(search_changed), view);
    g_signal_connect(prev, "clicked", G_CALLBACK(search_step), view);
    g_signal_connect(next, "clicked", G_CALLBACK(search_step), view);
    gtk_box_append(GTK_BOX(box), search);
    gtk_widget_set_vexpand(view, TRUE);
    gtk_box_append(GTK_BOX(box), view);
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(win), box);
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "shortcuts", "<Ctrl><Shift>question");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "preferences", "<Ctrl>comma");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "new-window", "<Ctrl><Shift>n");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "new-tab", "<Ctrl><Shift>t");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "close-tab", "<Ctrl><Shift>w");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "copy", "<Ctrl><Shift>c");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "paste", "<Ctrl><Shift>v");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "zoom-in", "<Ctrl>plus");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "zoom-out", "<Ctrl>minus");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "zoom-reset", "<Ctrl>0");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "find", "<Ctrl><Shift>f");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "reset", "<Ctrl><Shift>r");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "select-all", "<Ctrl><Shift>a");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "next-tab", "<Ctrl>Page_Down");
    add_action(app, GTK_WINDOW(win), ADW_TAB_VIEW(view), "previous-tab", "<Ctrl>Page_Up");
    g_signal_connect_object(win, "close-request", G_CALLBACK(confirm_close_window), view, 0);
    g_signal_connect(view, "close-page", G_CALLBACK(confirm_close_tab), NULL);
    g_signal_connect(view, "notify::n-pages", G_CALLBACK(pages_changed), win);
    g_signal_connect(view, "notify::selected-page", G_CALLBACK(selected_changed), NULL);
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
