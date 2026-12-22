#include "icon.h"

#include <libxfce4panel/libxfce4panel.h>

#include <gio/gio.h>
#include <string.h>

#define PPD_NAME "net.hadess.PowerProfiles"
#define PPD_PATH "/net/hadess/PowerProfiles"
#define PPD_IFACE "net.hadess.PowerProfiles"

typedef struct _Plugin Plugin;

struct _Plugin
{
  XfcePanelPlugin *panel;
  GtkWidget *button;
  GtkWidget *row;
  GtkWidget *icon;
  GtkWidget *abbrev_label;
  GtkWidget *abbrev_item;
  GDBusProxy *proxy;
  GCancellable *cancellable;
  GPtrArray *profiles;
  GPtrArray *menu_items;
  char *active;
  gboolean updating_menu;
  gboolean show_abbrev;
  gboolean dead;
  gboolean load_pending;
  int pending_calls;
  guint32 last_cycle_time;
};

static int
profile_rank (const char *id)
{
  if (g_strcmp0 (id, "power-saver") == 0)
    return 0;
  if (g_strcmp0 (id, "balanced") == 0)
    return 1;
  if (g_strcmp0 (id, "performance") == 0)
    return 2;
  return 10;
}

static int
compare_profiles (gconstpointer a,
                  gconstpointer b)
{
  const char *sa = *(const char *const *) a;
  const char *sb = *(const char *const *) b;
  int rank = profile_rank (sa) - profile_rank (sb);

  if (rank != 0)
    return rank;
  return g_strcmp0 (sa, sb);
}

static void plugin_refresh (Plugin *plugin);
static void plugin_update_appearance (Plugin *plugin);
static void plugin_try_free (Plugin *plugin);

static void
plugin_try_free (Plugin *plugin)
{
  if (!plugin->dead || plugin->pending_calls > 0 || plugin->load_pending)
    return;

  g_clear_pointer (&plugin->active, g_free);
  g_clear_pointer (&plugin->profiles, g_ptr_array_unref);
  g_free (plugin);
}

static void
on_set_done (GObject *source,
             GAsyncResult *result,
             gpointer user_data)
{
  Plugin *plugin = user_data;
  GError *error = NULL;
  GVariant *reply;

  reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (reply != NULL)
    g_variant_unref (reply);

  plugin->pending_calls--;
  if (plugin->dead)
    {
      g_clear_error (&error);
      plugin_try_free (plugin);
      return;
    }

  if (error != NULL)
    {
      g_warning ("Could not change power profile: %s", error->message);
      g_error_free (error);
      plugin_refresh (plugin);
    }
}

static void
plugin_set_profile (Plugin *plugin,
                    const char *id)
{
  g_free (plugin->active);
  plugin->active = g_strdup (id);
  plugin_update_appearance (plugin);

  if (plugin->proxy == NULL || plugin->dead)
    return;

  plugin->pending_calls++;
  g_dbus_connection_call (g_dbus_proxy_get_connection (plugin->proxy),
                          PPD_NAME,
                          PPD_PATH,
                          "org.freedesktop.DBus.Properties",
                          "Set",
                          g_variant_new ("(ssv)",
                                         PPD_IFACE,
                                         "ActiveProfile",
                                         g_variant_new_string (id)),
                          NULL,
                          G_DBUS_CALL_FLAGS_NONE,
                          -1,
                          plugin->cancellable,
                          on_set_done,
                          plugin);
}

static void
on_profile_activate (GtkCheckMenuItem *item,
                     Plugin *plugin)
{
  const char *id;

  if (plugin->updating_menu)
    return;
  if (!gtk_check_menu_item_get_active (item))
    return;

  /* Radio items are marked active while the menu is built. A click only
   * counts once that item is inside a visible menu. */
  {
    GtkWidget *parent = gtk_widget_get_parent (GTK_WIDGET (item));
    if (parent == NULL || !gtk_widget_get_visible (parent))
      return;
  }

  id = g_object_get_data (G_OBJECT (item), "profile-id");
  if (id == NULL || g_strcmp0 (id, plugin->active) == 0)
    return;

  plugin_set_profile (plugin, id);
}

static gboolean
on_draw_icon (GtkWidget *widget,
              cairo_t *cr,
              gpointer user_data)
{
  const char *id = user_data;
  int size;

  (void) widget;
  if (id == NULL || id[0] == '\0')
    id = NULL;

  size = 16;
  profile_icon_draw (cr, size, id);
  return FALSE;
}

static GtkWidget *
colored_icon (const char *id)
{
  GtkWidget *area;

  area = gtk_drawing_area_new ();
  gtk_widget_set_size_request (area, 16, 16);
  g_signal_connect_after (area, "draw", G_CALLBACK (on_draw_icon), (gpointer) id);
  return area;
}

static GtkWidget *
profile_menu_item (Plugin *plugin,
                   GSList **group,
                   const char *id)
{
  GtkWidget *item;
  GtkWidget *box;
  GtkWidget *icon;
  GtkWidget *label;
  char *owned_id;

  (void) plugin;
  item = gtk_radio_menu_item_new (*group);
  *group = gtk_radio_menu_item_get_group (GTK_RADIO_MENU_ITEM (item));

  owned_id = g_strdup (id);
  g_object_set_data_full (G_OBJECT (item), "profile-id", owned_id, g_free);

  box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  icon = colored_icon (owned_id);
  label = gtk_label_new (profile_display_name (id));
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_box_pack_start (GTK_BOX (box), icon, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (box), label, FALSE, FALSE, 0);
  gtk_container_add (GTK_CONTAINER (item), box);

  gtk_widget_show_all (item);
  return item;
}

static gboolean
context_menu_is_open (Plugin *plugin)
{
  GtkWidget *item;
  GtkWidget *parent;

  if (plugin->menu_items->len == 0)
    return FALSE;

  item = g_ptr_array_index (plugin->menu_items, 0);
  parent = gtk_widget_get_parent (item);
  return parent != NULL && gtk_widget_get_visible (parent);
}

static gboolean
context_items_match (Plugin *plugin)
{
  guint i;

  if (plugin->profiles->len == 0)
    {
      GtkWidget *item;

      if (plugin->menu_items->len != 1)
        return FALSE;
      item = g_ptr_array_index (plugin->menu_items, 0);
      return g_object_get_data (G_OBJECT (item), "profile-id") == NULL;
    }

  if (plugin->menu_items->len != plugin->profiles->len)
    return FALSE;

  for (i = 0; i < plugin->profiles->len; i++)
    {
      GtkWidget *item = g_ptr_array_index (plugin->menu_items, i);
      const char *id = g_object_get_data (G_OBJECT (item), "profile-id");

      if (g_strcmp0 (id, g_ptr_array_index (plugin->profiles, i)) != 0)
        return FALSE;
    }

  return TRUE;
}

static void
context_sync_checks (Plugin *plugin)
{
  guint i;

  plugin->updating_menu = TRUE;
  for (i = 0; i < plugin->menu_items->len; i++)
    {
      GtkWidget *item = g_ptr_array_index (plugin->menu_items, i);
      const char *id = g_object_get_data (G_OBJECT (item), "profile-id");

      if (!GTK_IS_CHECK_MENU_ITEM (item))
        continue;
      gtk_check_menu_item_set_active (GTK_CHECK_MENU_ITEM (item),
                                      g_strcmp0 (id, plugin->active) == 0);
    }
  plugin->updating_menu = FALSE;
}

static void
plugin_save_settings (XfcePanelPlugin *panel,
                      Plugin *plugin)
{
  GKeyFile *keyfile;
  gchar *file;

  if (plugin->dead)
    return;

  file = xfce_panel_plugin_save_location (panel, TRUE);
  if (file == NULL)
    return;

  keyfile = g_key_file_new ();
  g_key_file_set_boolean (keyfile, "Settings", "ShowAbbreviation", plugin->show_abbrev);
  g_key_file_save_to_file (keyfile, file, NULL);
  g_key_file_unref (keyfile);
  g_free (file);
}

static void
plugin_load_settings (Plugin *plugin)
{
  GKeyFile *keyfile;
  gchar *file;
  GError *error = NULL;

  file = xfce_panel_plugin_lookup_rc_file (plugin->panel);
  if (file == NULL)
    return;

  keyfile = g_key_file_new ();
  if (g_key_file_load_from_file (keyfile, file, G_KEY_FILE_NONE, &error))
    plugin->show_abbrev = g_key_file_get_boolean (keyfile, "Settings", "ShowAbbreviation", NULL);
  g_clear_error (&error);
  g_key_file_unref (keyfile);
  g_free (file);
}

static int
plugin_content_length (Plugin *plugin)
{
  GtkRequisition minimum;
  GtkRequisition natural;
  const char *abbrev = "";
  int length;

  if (plugin->show_abbrev)
    abbrev = profile_abbrev (plugin->active);

  if (abbrev[0] == '\0')
    {
      gtk_widget_hide (plugin->abbrev_label);
      return 22;
    }

  gtk_label_set_text (GTK_LABEL (plugin->abbrev_label), abbrev);
  gtk_widget_show (plugin->abbrev_label);
  gtk_widget_get_preferred_size (plugin->button, &minimum, &natural);

  if (xfce_panel_plugin_get_orientation (plugin->panel) == GTK_ORIENTATION_VERTICAL)
    length = natural.height;
  else
    length = natural.width;

  if (length < 22)
    length = 22;
  return length;
}

static void
plugin_apply_layout (Plugin *plugin)
{
  GtkOrientation orientation;
  int size;
  int length;

  orientation = xfce_panel_plugin_get_orientation (plugin->panel);
  gtk_orientable_set_orientation (GTK_ORIENTABLE (plugin->row), orientation);

  length = plugin_content_length (plugin);
  size = xfce_panel_plugin_get_size (plugin->panel);
  if (size < 1)
    size = -1;

  if (orientation == GTK_ORIENTATION_HORIZONTAL)
    gtk_widget_set_size_request (GTK_WIDGET (plugin->panel), length, size);
  else
    gtk_widget_set_size_request (GTK_WIDGET (plugin->panel), size, length);

  gtk_widget_queue_resize (GTK_WIDGET (plugin->panel));
}

static void
on_abbrev_toggled (GtkCheckMenuItem *item,
                   Plugin *plugin)
{
  if (plugin->updating_menu || plugin->dead)
    return;

  plugin->show_abbrev = gtk_check_menu_item_get_active (item);
  plugin_apply_layout (plugin);
  plugin_save_settings (plugin->panel, plugin);
}

static void
context_add_abbrev_item (Plugin *plugin)
{
  GtkWidget *item;

  item = gtk_check_menu_item_new_with_label ("Show abbreviation");
  plugin->updating_menu = TRUE;
  gtk_check_menu_item_set_active (GTK_CHECK_MENU_ITEM (item), plugin->show_abbrev);
  plugin->updating_menu = FALSE;
  g_signal_connect (item, "toggled", G_CALLBACK (on_abbrev_toggled), plugin);
  gtk_widget_show (item);
  xfce_panel_plugin_menu_insert_item (plugin->panel, GTK_MENU_ITEM (item));
  plugin->abbrev_item = item;
}

static void
context_install_items (Plugin *plugin)
{
  GSList *group = NULL;
  guint i;

  if (context_menu_is_open (plugin))
    return;

  plugin->abbrev_item = NULL;
  g_ptr_array_set_size (plugin->menu_items, 0);
  xfce_panel_plugin_menu_destroy (plugin->panel);

  if (plugin->profiles->len == 0)
    {
      GtkWidget *item = gtk_menu_item_new_with_label ("Power profiles unavailable");

      gtk_widget_set_sensitive (item, FALSE);
      gtk_widget_show (item);
      xfce_panel_plugin_menu_insert_item (plugin->panel, GTK_MENU_ITEM (item));
      g_ptr_array_add (plugin->menu_items, item);
      context_add_abbrev_item (plugin);
      return;
    }

  plugin->updating_menu = TRUE;
  for (i = 0; i < plugin->profiles->len; i++)
    {
      const char *id = g_ptr_array_index (plugin->profiles, i);
      GtkWidget *item = profile_menu_item (plugin, &group, id);

      if (g_strcmp0 (id, plugin->active) == 0)
        gtk_check_menu_item_set_active (GTK_CHECK_MENU_ITEM (item), TRUE);
      g_signal_connect (item, "activate", G_CALLBACK (on_profile_activate), plugin);
      xfce_panel_plugin_menu_insert_item (plugin->panel, GTK_MENU_ITEM (item));
      g_ptr_array_add (plugin->menu_items, item);
    }
  plugin->updating_menu = FALSE;
  context_add_abbrev_item (plugin);
}

static void
plugin_cycle (Plugin *plugin)
{
  guint i;
  guint next = 0;

  if (plugin->profiles->len == 0)
    return;

  for (i = 0; i < plugin->profiles->len; i++)
    {
      if (g_strcmp0 (g_ptr_array_index (plugin->profiles, i), plugin->active) == 0)
        {
          next = (i + 1) % plugin->profiles->len;
          break;
        }
    }

  plugin_set_profile (plugin, g_ptr_array_index (plugin->profiles, next));
}

static gboolean
on_draw_button (GtkWidget *widget,
                cairo_t *cr,
                Plugin *plugin)
{
  int width;
  int height;
  int size;

  width = gtk_widget_get_allocated_width (widget);
  height = gtk_widget_get_allocated_height (widget);
  size = MIN (width, height);
  if (size < 8)
    return FALSE;

  cairo_save (cr);
  cairo_translate (cr, (width - size) / 2.0, (height - size) / 2.0);
  profile_icon_draw (cr, size, plugin->active);
  cairo_restore (cr);
  return FALSE;
}

static void
plugin_update_appearance (Plugin *plugin)
{
  const char *name;

  if (plugin->icon != NULL)
    gtk_widget_queue_draw (plugin->icon);

  if (plugin->abbrev_label != NULL)
    plugin_apply_layout (plugin);

  name = profile_display_name (plugin->active);
  gtk_widget_set_tooltip_text (plugin->button, name);
}

static void
plugin_refresh (Plugin *plugin)
{
  const char *owner = NULL;

  if (plugin->dead)
    return;
  GVariant *active = NULL;
  GVariant *profiles = NULL;
  GVariantIter iter;
  GVariant *dict = NULL;

  g_ptr_array_set_size (plugin->profiles, 0);
  g_clear_pointer (&plugin->active, g_free);

  if (plugin->proxy != NULL)
    owner = g_dbus_proxy_get_name_owner (plugin->proxy);

  if (owner != NULL)
    {
      active = g_dbus_proxy_get_cached_property (plugin->proxy, "ActiveProfile");
      if (active != NULL)
        {
          plugin->active = g_variant_dup_string (active, NULL);
          g_variant_unref (active);
        }

      profiles = g_dbus_proxy_get_cached_property (plugin->proxy, "Profiles");
      if (profiles != NULL)
        {
          g_variant_iter_init (&iter, profiles);
          while (g_variant_iter_loop (&iter, "@a{sv}", &dict))
            {
              const char *id = NULL;

              if (g_variant_lookup (dict, "Profile", "&s", &id) && id != NULL && id[0] != '\0')
                g_ptr_array_add (plugin->profiles, g_strdup (id));
            }
          g_variant_unref (profiles);
        }

      g_ptr_array_sort (plugin->profiles, compare_profiles);
    }

  plugin_update_appearance (plugin);

  if (context_items_match (plugin))
    context_sync_checks (plugin);
  else
    context_install_items (plugin);
}

static gboolean
on_button_release (GtkWidget *widget,
                   GdkEventButton *event,
                   Plugin *plugin)
{
  guint modifiers;

  modifiers = event->state & gtk_accelerator_get_default_mod_mask ();
  if (event->type == GDK_BUTTON_RELEASE
      && event->button == 1
      && modifiers == 0)
    {
      if (event->time != plugin->last_cycle_time)
        {
          plugin->last_cycle_time = event->time;
          plugin_cycle (plugin);
        }
      if (GTK_IS_TOGGLE_BUTTON (plugin->button))
        gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (plugin->button), FALSE);
      return TRUE;
    }

  (void) widget;
  return FALSE;
}

static gboolean
on_size_changed (XfcePanelPlugin *panel,
                 gint size,
                 Plugin *plugin)
{
  GtkOrientation orientation;

  orientation = xfce_panel_plugin_get_orientation (panel);
  if (orientation == GTK_ORIENTATION_HORIZONTAL)
    gtk_widget_set_size_request (GTK_WIDGET (panel), plugin_content_length (plugin), size);
  else
    gtk_widget_set_size_request (GTK_WIDGET (panel), size, plugin_content_length (plugin));

  if (plugin->icon != NULL)
    gtk_widget_queue_draw (plugin->icon);
  return TRUE;
}

static void
on_orientation_changed (XfcePanelPlugin *panel,
                        GtkOrientation orientation,
                        Plugin *plugin)
{
  (void) panel;
  (void) orientation;
  plugin_apply_layout (plugin);
}

static void
on_icon_notify (GObject *object,
                GParamSpec *pspec,
                Plugin *plugin)
{
  (void) object;
  (void) pspec;
  plugin_update_appearance (plugin);
}

static void
on_properties_changed (GDBusProxy *proxy,
                       GVariant *changed,
                       GStrv invalidated,
                       Plugin *plugin)
{
  (void) proxy;
  (void) changed;
  (void) invalidated;
  plugin_refresh (plugin);
}

static void
on_name_owner_notify (GObject *object,
                      GParamSpec *pspec,
                      Plugin *plugin)
{
  (void) object;
  (void) pspec;
  plugin_refresh (plugin);
}

static void
on_proxy_ready (GObject *source,
                GAsyncResult *result,
                gpointer user_data)
{
  Plugin *plugin = user_data;
  GError *error = NULL;
  GDBusProxy *proxy;

  (void) source;
  proxy = g_dbus_proxy_new_for_bus_finish (result, &error);
  plugin->load_pending = FALSE;

  if (plugin->dead)
    {
      g_clear_object (&proxy);
      g_clear_error (&error);
      plugin_try_free (plugin);
      return;
    }

  if (error != NULL)
    {
      g_warning ("Power profiles: %s", error->message);
      g_error_free (error);
      plugin_refresh (plugin);
      return;
    }

  plugin->proxy = proxy;
  g_signal_connect (proxy, "g-properties-changed", G_CALLBACK (on_properties_changed), plugin);
  g_signal_connect (proxy, "notify::g-name-owner", G_CALLBACK (on_name_owner_notify), plugin);
  plugin_refresh (plugin);
}

static void
plugin_free (XfcePanelPlugin *panel,
             Plugin *plugin)
{
  (void) panel;

  plugin->dead = TRUE;
  g_cancellable_cancel (plugin->cancellable);

  g_clear_object (&plugin->proxy);
  g_clear_object (&plugin->cancellable);
  g_clear_pointer (&plugin->menu_items, g_ptr_array_unref);
  plugin_try_free (plugin);
}

static void
powerprofiles_construct (XfcePanelPlugin *panel)
{
  Plugin *plugin;

  plugin = g_new0 (Plugin, 1);
  plugin->panel = panel;
  plugin->profiles = g_ptr_array_new_with_free_func (g_free);
  plugin->menu_items = g_ptr_array_new ();
  plugin->cancellable = g_cancellable_new ();

  xfce_panel_plugin_set_small (panel, TRUE);
  xfce_panel_plugin_set_shrink (panel, FALSE);
  gtk_widget_set_size_request (GTK_WIDGET (panel), 22, -1);

  plugin->button = xfce_panel_create_toggle_button ();
  plugin->row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 3);
  gtk_widget_set_halign (plugin->row, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (plugin->row, GTK_ALIGN_CENTER);
  plugin->icon = gtk_drawing_area_new ();
  gtk_widget_set_size_request (plugin->icon, 16, 16);
  g_signal_connect_after (plugin->icon, "draw", G_CALLBACK (on_draw_button), plugin);
  plugin->abbrev_label = gtk_label_new ("");
  {
    PangoAttrList *attrs = pango_attr_list_new ();
    pango_attr_list_insert (attrs, pango_attr_weight_new (PANGO_WEIGHT_BOLD));
    gtk_label_set_attributes (GTK_LABEL (plugin->abbrev_label), attrs);
    pango_attr_list_unref (attrs);
  }
  gtk_widget_set_margin_start (plugin->abbrev_label, 1);
  gtk_box_pack_start (GTK_BOX (plugin->row), plugin->icon, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (plugin->row), plugin->abbrev_label, FALSE, FALSE, 0);
  gtk_container_add (GTK_CONTAINER (plugin->button), plugin->row);
  gtk_container_add (GTK_CONTAINER (panel), plugin->button);
  xfce_panel_plugin_add_action_widget (panel, plugin->button);
  xfce_panel_plugin_add_action_widget (panel, plugin->abbrev_label);

  plugin_load_settings (plugin);

  g_signal_connect (plugin->button, "button-release-event", G_CALLBACK (on_button_release), plugin);
  g_signal_connect (panel, "button-release-event", G_CALLBACK (on_button_release), plugin);
  g_signal_connect (panel, "size-changed", G_CALLBACK (on_size_changed), plugin);
  g_signal_connect (panel, "orientation-changed", G_CALLBACK (on_orientation_changed), plugin);
  g_signal_connect (panel, "notify::icon-size", G_CALLBACK (on_icon_notify), plugin);
  g_signal_connect (panel, "save", G_CALLBACK (plugin_save_settings), plugin);
  g_signal_connect (panel, "free-data", G_CALLBACK (plugin_free), plugin);

  gtk_widget_show (plugin->icon);
  gtk_widget_show (plugin->row);
  gtk_widget_show (plugin->button);
  plugin_update_appearance (plugin);

  plugin->load_pending = TRUE;
  g_dbus_proxy_new_for_bus (G_BUS_TYPE_SYSTEM,
                            G_DBUS_PROXY_FLAGS_NONE,
                            NULL,
                            PPD_NAME,
                            PPD_PATH,
                            PPD_IFACE,
                            plugin->cancellable,
                            on_proxy_ready,
                            plugin);
}

XFCE_PANEL_PLUGIN_REGISTER (powerprofiles_construct);
