/*
 * SPDX-FileCopyrightText: 2026 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "fcitx-gclient/fcitxgclient.h"
#include "fcitx-gclient/fcitxgwatcher.h"
#include "fcitximcontext.h"
#include "fcitximcontextprivate.h"
#include "fcitxtheme.h"
#include "gtk4inputwindow.h"
#include <gio/gio.h>
#include <gtk/gtk.h>
#include <gtk/gtkimmodule.h>

namespace {

constexpr const char *TEST_IM_MODULE_ID = "fcitx-test";

void drainMainContext(int iterations = 10) {
    for (int i = 0; i < iterations; ++i) {
        g_main_context_iteration(nullptr, FALSE);
    }
}

void waitForWindowMapped(GtkWidget *win) {
    for (int i = 0; i < 200; ++i) {
        while (g_main_context_iteration(nullptr, FALSE)) {
        }
        GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(win));
        if (surface && gdk_surface_get_mapped(surface)) {
            return;
        }
        g_usleep(10000);
    }
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(win));
    g_assert_nonnull(surface);
    g_assert_true(gdk_surface_get_mapped(surface));
}

bool hasChildWithTypeName(GtkWidget *parent, const char *typeName) {
    for (GtkWidget *child = gtk_widget_get_first_child(parent);
         child != nullptr; child = gtk_widget_get_next_sibling(child)) {
        if (g_strcmp0(G_OBJECT_TYPE_NAME(child), typeName) == 0) {
            return true;
        }
    }
    return false;
}

class TestGtk4InputWindow : public fcitx::gtk::Gtk4InputWindow {
public:
    using Gtk4InputWindow::Gtk4InputWindow;

    void showDummyCandidate() {
        GPtrArray *preedit = g_ptr_array_new();
        GPtrArray *auxUp = g_ptr_array_new();
        GPtrArray *auxDown = g_ptr_array_new();
        GPtrArray *candidates = g_ptr_array_new();

        FcitxGCandidateItem item;
        item.label = g_strdup("1.");
        item.candidate = g_strdup("test");
        g_ptr_array_add(candidates, &item);

        updateUI(preedit, 0, auxUp, auxDown, candidates, 0, 0, false, false);

        g_free(item.label);
        g_free(item.candidate);
        g_ptr_array_unref(candidates);
        g_ptr_array_unref(auxDown);
        g_ptr_array_unref(auxUp);
        g_ptr_array_unref(preedit);
    }
};

void testWidgetFinalization() {
    GtkIMContext *probe = gtk_im_multicontext_new();
    g_assert_cmpstr(
        gtk_im_multicontext_get_context_id(GTK_IM_MULTICONTEXT(probe)), ==,
        TEST_IM_MODULE_ID);
    g_object_unref(probe);

    const GType widgetTypes[] = {GTK_TYPE_TEXT, GTK_TYPE_TEXT_VIEW};
    for (GType type : widgetTypes) {
        for (int i = 0; i < 10; ++i) {
            GtkWidget *widget = GTK_WIDGET(g_object_new(type, nullptr));
            g_object_ref_sink(widget);
            g_assert_nonnull(g_type_class_peek(FCITX_TYPE_IM_CONTEXT));

            GtkWidget *weakWidget = widget;
            g_object_add_weak_pointer(
                G_OBJECT(widget), reinterpret_cast<gpointer *>(&weakWidget));

            g_object_unref(widget);
            g_assert_null(weakWidget);
        }
    }
}

void testClientWidgetDisappears() {
    FcitxIMContext *context =
        FCITX_IM_CONTEXT(g_object_new(FCITX_TYPE_IM_CONTEXT, nullptr));
    g_assert_nonnull(context);

    GtkWidget *widget = gtk_text_new();
    g_object_ref_sink(widget);
    g_object_set(widget, "im-module", "gtk-im-context-none", nullptr);

    GtkWidget *weakWidget = widget;
    g_object_add_weak_pointer(G_OBJECT(widget),
                              reinterpret_cast<gpointer *>(&weakWidget));

    gtk_im_context_set_client_widget(GTK_IM_CONTEXT(context), widget);
    g_assert_true(context->client_widget == widget);

    // Drop widget without calling set_client_widget(NULL) first.
    g_object_unref(widget);
    g_assert_null(weakWidget);
    g_assert_null(context->client_widget);

    // Exercise IMContext operations after client_widget is gone.
    GdkRectangle rect = {0, 0, 10, 10};
    gtk_im_context_set_cursor_location(GTK_IM_CONTEXT(context), &rect);
    gtk_im_context_focus_in(GTK_IM_CONTEXT(context));
    drainMainContext();
    gtk_im_context_reset(GTK_IM_CONTEXT(context));
    gtk_im_context_focus_out(GTK_IM_CONTEXT(context));
    gtk_im_context_set_client_widget(GTK_IM_CONTEXT(context), nullptr);

    g_object_unref(context);
    drainMainContext();
}

void testCandidateWindowParentLifecycle() {
    FcitxGWatcher *watcher = fcitx_g_watcher_new();
    g_object_ref_sink(watcher);
    FcitxGClient *client = fcitx_g_client_new_with_watcher(watcher);
    fcitx::gtk::ClassicUIConfig config;

    // Case 1: Normal detach via setParent(nullptr) before parent is disposed.
    {
        GtkWidget *win = gtk_window_new();
        GtkWidget *text = gtk_text_new();
        g_object_set(text, "im-module", "gtk-im-context-none", nullptr);
        GtkWidget *weakText = text;
        g_object_add_weak_pointer(G_OBJECT(text),
                                  reinterpret_cast<gpointer *>(&weakText));

        gtk_window_set_child(GTK_WINDOW(win), text);
        gtk_window_present(GTK_WINDOW(win));
        waitForWindowMapped(win);

        TestGtk4InputWindow inputWindow(&config, client);
        inputWindow.setParent(text);
        inputWindow.setCursorRect({0, 0, 10, 10});
        inputWindow.showDummyCandidate();
        drainMainContext();

        g_assert_true(hasChildWithTypeName(text, "FcitxClientSidePopup"));

        inputWindow.setParent(nullptr);
        g_assert_false(hasChildWithTypeName(text, "FcitxClientSidePopup"));

        gtk_window_set_child(GTK_WINDOW(win), nullptr);
        gtk_window_destroy(GTK_WINDOW(win));
        drainMainContext();
        g_assert_null(weakText);
    }

    // Case 2: Parent is disposed without calling setParent(nullptr) first.
    {
        GtkWidget *win = gtk_window_new();
        GtkWidget *text = gtk_text_new();
        g_object_set(text, "im-module", "gtk-im-context-none", nullptr);
        GtkWidget *weakText = text;
        g_object_add_weak_pointer(G_OBJECT(text),
                                  reinterpret_cast<gpointer *>(&weakText));

        gtk_window_set_child(GTK_WINDOW(win), text);
        gtk_window_present(GTK_WINDOW(win));
        waitForWindowMapped(win);

        TestGtk4InputWindow inputWindow(&config, client);
        inputWindow.setParent(text);
        inputWindow.setCursorRect({0, 0, 10, 10});
        inputWindow.showDummyCandidate();
        drainMainContext();

        g_assert_true(hasChildWithTypeName(text, "FcitxClientSidePopup"));

        // Destroying the window disposes and finalizes text while inputWindow
        // still exists. Weak notify must unparent the popup cleanly without
        // GTK warnings or UAF on inputWindow destruction.
        gtk_window_set_child(GTK_WINDOW(win), nullptr);
        gtk_window_destroy(GTK_WINDOW(win));
        drainMainContext();
        g_assert_null(weakText);
    }

    g_object_unref(client);
    g_object_unref(watcher);
}

} // namespace

int main(int argc, char *argv[]) {
    g_setenv("GTK_A11Y", "none", FALSE);
    g_setenv("GTK_IM_MODULE", TEST_IM_MODULE_ID, TRUE);
    // Avoid loading system-installed GTK4 IM modules (which may register the
    // same FcitxIMContext GType).
    g_setenv("GTK_EXE_PREFIX", "/nonexistent", TRUE);
    g_test_init(&argc, &argv, nullptr);

    GTestDBus *bus = g_test_dbus_new(G_TEST_DBUS_NONE);
    g_test_dbus_up(bus);

    gtk_init();

    fcitx_im_context_register_type(nullptr);
    g_io_extension_point_implement(GTK_IM_MODULE_EXTENSION_POINT_NAME,
                                   FCITX_TYPE_IM_CONTEXT, TEST_IM_MODULE_ID,
                                   10);

    g_test_add_func("/gtk4/imcontext/widget-finalization",
                    testWidgetFinalization);
    g_test_add_func("/gtk4/imcontext/client-widget-disappears",
                    testClientWidgetDisappears);
    g_test_add_func("/gtk4/inputwindow/parent-lifecycle",
                    testCandidateWindowParentLifecycle);

    int ret = g_test_run();

    g_test_dbus_down(bus);
    g_object_unref(bus);
    return ret;
}
