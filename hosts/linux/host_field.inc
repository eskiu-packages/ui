// host_field.inc: a text input's props 104 to 107: read only, its placeholder's color (and the
// placeholder of a multiline one, which GtkTextView does not have) and its selection, told to
// the app and moved by command 17. The core cuts what is typed past the limit (104): GTK's
// would cut the app's text too. Part of host.cpp, which #includes it (one translation unit).

// Read only: the text can still be selected.
static void applyReadOnly(Node *node) {
    if (GTK_IS_TEXT_VIEW(node->content)) gtk_text_view_set_editable(GTK_TEXT_VIEW(node->content), !node->readOnly);
    else if (node->content) gtk_editable_set_editable(GTK_EDITABLE(node->content), !node->readOnly);
}

// The label over an empty multiline field.
static GtkWidget *hintOf(Node *node) { return (GtkWidget *)g_object_get_data(G_OBJECT(node->content), "ui-hint"); }
static void showHint(Node *node) {
    if (!node->content || !GTK_IS_TEXT_VIEW(node->content)) return;
    GtkWidget *hint = hintOf(node);
    if (hint) gtk_widget_set_visible(hint, gtk_text_buffer_get_char_count(gtk_text_view_get_buffer(GTK_TEXT_VIEW(node->content))) == 0);
}

// The placeholder, its color as a CSS class on the display.
static void applyPlaceholder(Node *node) {
    if (!node->content) return;
    GtkWidget *at = node->content;
    if (GTK_IS_TEXT_VIEW(at)) {
        GtkWidget *hint = hintOf(node);
        if (!hint && node->placeholder.empty()) return;
        if (!hint) {
            hint = gtk_label_new(nullptr);
            gtk_widget_set_can_target(hint, FALSE);
            gtk_text_view_add_overlay(GTK_TEXT_VIEW(at), hint, 0, 0);
            g_object_set_data(G_OBJECT(at), "ui-hint", hint);
        }
        gtk_label_set_text(GTK_LABEL(hint), node->placeholder.c_str());
        PangoAttrList *list = textAttributes(node, true, false);
        gtk_label_set_attributes(GTK_LABEL(hint), list);
        pango_attr_list_unref(list);
        if (node->hintColor) gtk_widget_remove_css_class(hint, "dim-label"); else gtk_widget_add_css_class(hint, "dim-label");
        showHint(node);
        at = hint;
    } else {
        gtk_entry_set_placeholder_text(GTK_ENTRY(at), node->placeholder.c_str());
        // GTK gives the placeholder the text's attributes: its own again, without their color.
        GtkWidget *text = gtk_widget_get_first_child(at);
        while (text && !GTK_IS_TEXT(text)) text = gtk_widget_get_next_sibling(text);
        for (GtkWidget *part = text ? gtk_widget_get_first_child(text) : nullptr; part; part = gtk_widget_get_next_sibling(part)) {
            if (!GTK_IS_LABEL(part)) continue;
            PangoAttrList *list = textAttributes(node, true, false);
            gtk_label_set_attributes(GTK_LABEL(part), list);
            pango_attr_list_unref(list);
        }
    }
    const char *old = (const char *)g_object_get_data(G_OBJECT(at), "ui-hint-class");
    if (old) gtk_widget_remove_css_class(at, old);
    g_object_set_data(G_OBJECT(at), "ui-hint-class", nullptr);
    if (!node->hintColor) return;
    static std::map<int, std::string> classes;
    auto found = classes.find(node->hintColor);
    if (found == classes.end()) {
        uint32_t v = (uint32_t)node->hintColor;
        char name[32], css[256];
        snprintf(name, sizeof name, "ui-hint-%08x", v);
        snprintf(css, sizeof css, "entry.%s > text > placeholder, label.%s { color: rgba(%u, %u, %u, %.3f); opacity: 1; }", name, name,
                 v >> 24, (v >> 16) & 255, (v >> 8) & 255, (v & 255) / 255.0);
        addCss(css);
        found = classes.emplace(node->hintColor, name).first;
    }
    gtk_widget_add_css_class(at, found->second.c_str());
    g_object_set_data(G_OBJECT(at), "ui-hint-class", (gpointer)found->second.c_str());
}

// Where the selection is, in characters.
static void selectionOf(Node *node, int *from, int *to) {
    if (GTK_IS_TEXT_VIEW(node->content)) {
        GtkTextIter a, b;
        gtk_text_buffer_get_selection_bounds(gtk_text_view_get_buffer(GTK_TEXT_VIEW(node->content)), &a, &b);
        *from = gtk_text_iter_get_offset(&a);
        *to = gtk_text_iter_get_offset(&b);
    } else if (!gtk_editable_get_selection_bounds(GTK_EDITABLE(node->content), from, to))
        *from = *to = gtk_editable_get_position(GTK_EDITABLE(node->content));
}
static void setSelection(Node *node, int from, int to) {
    if (!GTK_IS_TEXT_VIEW(node->content)) { gtk_editable_select_region(GTK_EDITABLE(node->content), from, to); return; }
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(node->content));
    GtkTextIter a, b;
    gtk_text_buffer_get_iter_at_offset(buffer, &a, from);
    gtk_text_buffer_get_iter_at_offset(buffer, &b, to);
    gtk_text_buffer_select_range(buffer, &b, &a);
}

// Tells the app where the selection is, once the edit that moved it was told.
static void selectionMoved(GtkWidget *content) {
    Node *node = nodeOfContent(content);
    if (!live(node) || !node->selecting || node->selectionAsked) return;
    node->selectionAsked = true;
    g_idle_add([](gpointer data) -> gboolean {
        auto found = nodes.find(GPOINTER_TO_INT(data));
        Node *node = found == nodes.end() ? nullptr : &*found->second;
        if (!node) return G_SOURCE_REMOVE;
        node->selectionAsked = false;
        if (!live(node) || !node->content || node->kind != 5) return G_SOURCE_REMOVE;
        int from = 0, to = 0;
        selectionOf(node, &from, &to);
        std::string text = inputText(node);
        int start = (int)(g_utf8_offset_to_pointer(text.c_str(), from) - text.c_str());
        int end = (int)(g_utf8_offset_to_pointer(text.c_str(), to) - text.c_str());
        if (start == node->toldStart && end == node->toldEnd) return G_SOURCE_REMOVE;
        node->toldStart = start; node->toldEnd = end;
        ui_dispatch_selection(node->id, node->generation, start, end);
        return G_SOURCE_REMOVE;
    }, GINT_TO_POINTER(node->id));
}
static void watchSelection(Node *node) {
    if (!node->selecting || !node->content || g_object_get_data(G_OBJECT(node->content), "ui-selection")) return;
    g_object_set_data(G_OBJECT(node->content), "ui-selection", node->content);
    if (GTK_IS_TEXT_VIEW(node->content))
        g_signal_connect(gtk_text_view_get_buffer(GTK_TEXT_VIEW(node->content)), "mark-set",
                         G_CALLBACK(+[](GtkTextBuffer *, GtkTextIter *, GtkTextMark *, gpointer view) { selectionMoved(GTK_WIDGET(view)); }), node->content);
    for (const char *signal : {"notify::cursor-position", "notify::selection-bound"}) {
        GObject *source = GTK_IS_TEXT_VIEW(node->content) ? G_OBJECT(gtk_text_view_get_buffer(GTK_TEXT_VIEW(node->content))) : G_OBJECT(node->content);
        g_signal_connect(source, signal, G_CALLBACK(+[](GObject *, GParamSpec *, gpointer view) { selectionMoved(GTK_WIDGET(view)); }), node->content);
    }
}

// Command 17: the field focused, its text selected between two bytes.
static void selectText(int id, int from, int to) {
    auto found = nodes.find(id);
    if (found == nodes.end() || found->second->kind != 5 || !found->second->content) return;
    Node *node = &*found->second;
    gtk_widget_grab_focus(node->content);
    std::string text = inputText(node);
    int size = (int)text.size();
    setSelection(node, (int)g_utf8_strlen(text.c_str(), std::min(from, size)), (int)g_utf8_strlen(text.c_str(), std::min(to, size)));
}

static void applyFieldProp(Node *node, int code, int value) {
    if (node->kind != 5) return;
    if (code == 105) { node->readOnly = value != 0; applyReadOnly(node); }
    else if (code == 106) { node->hintColor = value; applyPlaceholder(node); }
    else if (code == 107) { node->selecting = value != 0; watchSelection(node); }
}
