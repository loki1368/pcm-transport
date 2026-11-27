#include "pcmtp/gui/PlaylistStreamView.hpp"

#include <gtk/gtk.h>
#include <pango/pango.h>

#include <string>

#include "pcmtp/stream/StreamPlaybackManager.hpp"

namespace pcmtp {
namespace {

constexpr const char* kPlaylistPlayingIndexKey = "pcmtp-playing-index";
constexpr const char* kPlaylistPlayingRowEnabledKey = "pcmtp-playing-row-enabled";
constexpr const char* kPlaylistBoldLetterSpacingKey = "pcmtp-bold-letter-spacing";

int compute_playlist_bold_letter_spacing(GtkWidget* widget) {
    if (widget == nullptr) {
        return 0;
    }
    PangoContext* context = gtk_widget_get_pango_context(widget);
    if (context == nullptr) {
        return 0;
    }

    // Mix Latin, Cyrillic, and digits so the average extra bold width
    // matches typical playlist cells.
    const char* sample = "AaBbMmWwIi 0123456789 АбвГдЖзИкЛмНпрСтУфХчШщ";
    PangoLayout* layout = pango_layout_new(context);
    pango_layout_set_text(layout, sample, -1);

    PangoRectangle logical{};
    pango_layout_get_extents(layout, nullptr, &logical);
    const int normal_width = logical.width;

    const PangoFontDescription* base = pango_context_get_font_description(context);
    if (base == nullptr) {
        g_object_unref(layout);
        return 0;
    }
    PangoFontDescription* bold_desc = pango_font_description_copy(base);
    pango_font_description_set_weight(bold_desc, PANGO_WEIGHT_BOLD);
    pango_layout_set_font_description(layout, bold_desc);
    pango_layout_get_extents(layout, nullptr, &logical);
    const int bold_width = logical.width;
    pango_font_description_free(bold_desc);
    g_object_unref(layout);

    const glong n_chars = g_utf8_strlen(sample, -1);
    if (n_chars < 2 || bold_width <= normal_width) {
        return 0;
    }
    return -((bold_width - normal_width) / static_cast<int>(n_chars - 1));
}

int playlist_bold_letter_spacing(GtkWidget* widget) {
    if (widget == nullptr) {
        return 0;
    }
    const auto* cached = static_cast<const int*>(
        g_object_get_data(G_OBJECT(widget), kPlaylistBoldLetterSpacingKey));
    if (cached != nullptr) {
        return *cached;
    }
    int* spacing = g_new(int, 1);
    *spacing = compute_playlist_bold_letter_spacing(widget);
    g_object_set_data_full(G_OBJECT(widget),
                           kPlaylistBoldLetterSpacingKey,
                           spacing,
                           g_free);
    return *spacing;
}

void on_playlist_style_updated(GtkWidget* widget, gpointer) {
    g_object_set_data(G_OBJECT(widget), kPlaylistBoldLetterSpacingKey, nullptr);
}

bool playlist_row_is_playing_impl(GtkTreeView* view, GtkTreeModel* model, GtkTreeIter* iter) {
    if (view == nullptr || model == nullptr || iter == nullptr) {
        return false;
    }
    const auto* playing_enabled = g_object_get_data(G_OBJECT(view), kPlaylistPlayingRowEnabledKey);
    if (playing_enabled == nullptr) {
        return false;
    }
    const auto* playing_index = static_cast<const std::size_t*>(
        g_object_get_data(G_OBJECT(view), kPlaylistPlayingIndexKey));
    if (playing_index == nullptr) {
        return false;
    }
    int row_index = -1;
    gtk_tree_model_get(model, iter, 0, &row_index, -1);
    return row_index >= 0 && static_cast<std::size_t>(row_index) == *playing_index;
}

void on_playlist_row_cell_data(GtkTreeViewColumn* column,
                               GtkCellRenderer* cell,
                               GtkTreeModel* model,
                               GtkTreeIter* iter,
                               gpointer user_data) {
    GtkTreeView* view = GTK_TREE_VIEW(gtk_tree_view_column_get_tree_view(column));
    GtkTreePath* path = gtk_tree_model_get_path(model, iter);
    const int model_column = GPOINTER_TO_INT(user_data);
    const bool playing = playlist_row_is_playing_impl(view, model, iter);

    gboolean broken = FALSE;
    gtk_tree_model_get(model, iter, playlist_stream_broken_column(), &broken, -1);

    gboolean selected = FALSE;
    if (view != nullptr && path != nullptr) {
        GtkTreeSelection* selection = gtk_tree_view_get_selection(view);
        selected = gtk_tree_selection_path_is_selected(selection, path);
    }

    const GdkRGBA normal_selected_bg = {0.435f, 0.467f, 0.502f, 1.0f};
    const GdkRGBA normal_selected_fg = {1.0f, 1.0f, 1.0f, 1.0f};
    const char* broken_color = selected ? "#ff9a9a" : "#c44";

    gchar* text = nullptr;
    if (model_column >= 0) {
        gtk_tree_model_get(model, iter, model_column, &text, -1);
    }
    const std::string cell_text = text != nullptr ? text : std::string();

    PangoAttrList* attrs = nullptr;
    if (playing && view != nullptr) {
        const int spacing = playlist_bold_letter_spacing(GTK_WIDGET(view));
        if (spacing != 0) {
            attrs = pango_attr_list_new();
            pango_attr_list_insert(attrs, pango_attr_letter_spacing_new(spacing));
        }
    }

    if (broken) {
        GdkRGBA broken_fg{};
        gdk_rgba_parse(&broken_fg, broken_color);
        g_object_set(G_OBJECT(cell),
                       "markup", nullptr,
                       "text", cell_text.c_str(),
                       "foreground-rgba", &broken_fg,
                       "foreground-set", TRUE,
                       "weight", playing ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL,
                       "weight-set", TRUE,
                       "attributes", attrs,
                       "cell-background-set", selected ? TRUE : FALSE,
                       nullptr);
        if (selected) {
            g_object_set(G_OBJECT(cell), "cell-background-rgba", &normal_selected_bg, nullptr);
        }
    } else if (selected) {
        g_object_set(G_OBJECT(cell),
                       "markup", nullptr,
                       "text", cell_text.c_str(),
                       "foreground-rgba", &normal_selected_fg,
                       "foreground-set", TRUE,
                       "cell-background-rgba", &normal_selected_bg,
                       "cell-background-set", TRUE,
                       "weight", playing ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL,
                       "weight-set", TRUE,
                       "attributes", attrs,
                       nullptr);
    } else {
        g_object_set(G_OBJECT(cell),
                       "markup", nullptr,
                       "text", cell_text.c_str(),
                       "foreground-set", FALSE,
                       "cell-background-set", FALSE,
                       "weight", playing ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL,
                       "weight-set", TRUE,
                       "attributes", attrs,
                       nullptr);
    }
    if (attrs != nullptr) {
        pango_attr_list_unref(attrs);
    }

    g_free(text);
    if (path != nullptr) {
        gtk_tree_path_free(path);
    }
}

void on_playlist_selection_changed(GtkTreeSelection* selection, gpointer /*user_data*/) {
    GtkTreeView* view = gtk_tree_selection_get_tree_view(selection);
    if (view != nullptr) {
        gtk_widget_queue_draw(GTK_WIDGET(view));
    }
}

void set_playlist_column_cell_styler(GtkTreeViewColumn* column, int model_column) {
    if (column == nullptr || model_column < 0) {
        return;
    }
    GList* renderers = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(column));
    for (GList* node = renderers; node != nullptr; node = node->next) {
        gtk_tree_view_column_set_cell_data_func(column,
                                                GTK_CELL_RENDERER(node->data),
                                                on_playlist_row_cell_data,
                                                GINT_TO_POINTER(model_column),
                                                nullptr);
    }
    g_list_free(renderers);
}

} // namespace

bool playlist_row_is_playing(GtkTreeView* view, GtkTreeModel* model, GtkTreeIter* iter) {
    return playlist_row_is_playing_impl(view, model, iter);
}

void refresh_playlist_row_styles(GtkWidget* playlist_view) {
    if (playlist_view != nullptr) {
        gtk_widget_queue_draw(playlist_view);
    }
}

void set_playlist_playing_row_enabled(GtkWidget* playlist_view, bool enabled) {
    if (playlist_view == nullptr) {
        return;
    }
    g_object_set_data(G_OBJECT(playlist_view),
                      kPlaylistPlayingRowEnabledKey,
                      enabled ? GINT_TO_POINTER(1) : nullptr);
    gtk_widget_queue_draw(playlist_view);
}

void install_playlist_stream_styling(GtkTreeView* view,
                                     GtkTreeViewColumn* col_track,
                                     GtkTreeViewColumn* col_artist,
                                     GtkTreeViewColumn* col_title,
                                     GtkTreeViewColumn* col_album,
                                     GtkTreeViewColumn* col_source,
                                     int col_trackno_id,
                                     int col_artist_id,
                                     int col_title_id,
                                     int col_album_id,
                                     int col_source_id,
                                     const std::size_t* playing_index) {
    if (view != nullptr && playing_index != nullptr) {
        g_object_set_data(G_OBJECT(view),
                          kPlaylistPlayingIndexKey,
                          const_cast<std::size_t*>(playing_index));
    }

    set_playlist_column_cell_styler(col_track, col_trackno_id);
    set_playlist_column_cell_styler(col_artist, col_artist_id);
    set_playlist_column_cell_styler(col_title, col_title_id);
    set_playlist_column_cell_styler(col_album, col_album_id);
    set_playlist_column_cell_styler(col_source, col_source_id);

    if (view != nullptr &&
        g_object_get_data(G_OBJECT(view), "pcmtp-stream-selection-styled") == nullptr) {
        GtkTreeSelection* playlist_selection = gtk_tree_view_get_selection(view);
        g_signal_connect(playlist_selection, "changed", G_CALLBACK(on_playlist_selection_changed), nullptr);
        g_signal_connect(view, "style-updated", G_CALLBACK(on_playlist_style_updated), nullptr);
        g_object_set_data(G_OBJECT(view), "pcmtp-stream-selection-styled", GINT_TO_POINTER(1));
    }
}

PlaylistStreamRowValues playlist_stream_row_values(const StreamPlaybackManager& manager,
                                                   bool is_stream,
                                                   const std::string& audio_file_path,
                                                   int track_number) {
    PlaylistStreamRowValues values;
    const bool stream_broken = is_stream && manager.is_broken(audio_file_path);
    values.stream_broken = stream_broken ? TRUE : FALSE;
    values.track_number = stream_broken
        ? ("× " + std::to_string(track_number))
        : std::to_string(track_number);
    return values;
}

} // namespace pcmtp
