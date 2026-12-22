#include "icon.h"

#include <glib.h>
#include <string.h>

typedef struct
{
  double r;
  double g;
  double b;
} Rgb;

static Rgb
profile_color (const char *profile_id)
{
  if (g_strcmp0 (profile_id, "power-saver") == 0)
    return (Rgb){ 0.86, 0.18, 0.18 };
  if (g_strcmp0 (profile_id, "balanced") == 0)
    return (Rgb){ 0.18, 0.68, 0.36 };
  if (g_strcmp0 (profile_id, "performance") == 0)
    return (Rgb){ 0.90, 0.70, 0.14 };
  return (Rgb){ 0.55, 0.57, 0.60 };
}

const char *
profile_display_name (const char *profile_id)
{
  if (profile_id == NULL || profile_id[0] == '\0')
    return "Unavailable";
  if (strcmp (profile_id, "power-saver") == 0)
    return "Power Saver";
  if (strcmp (profile_id, "balanced") == 0)
    return "Balanced";
  if (strcmp (profile_id, "performance") == 0)
    return "Performance";
  return profile_id;
}

const char *
profile_abbrev (const char *profile_id)
{
  if (profile_id == NULL)
    return "";
  if (strcmp (profile_id, "power-saver") == 0)
    return "Sav";
  if (strcmp (profile_id, "balanced") == 0)
    return "Bal";
  if (strcmp (profile_id, "performance") == 0)
    return "Per";
  return "";
}

static void
bolt_path (cairo_t *cr,
           double cx,
           double cy,
           double s)
{
  /* Chunky bolt, centered, in units of s (about half the icon). */
  static const double pts[][2] = {
    { -0.08, -0.90 },
    {  0.30, -0.90 },
    {  0.02, -0.08 },
    {  0.48, -0.08 },
    { -0.22,  0.92 },
    {  0.02,  0.06 },
    { -0.46,  0.06 },
  };
  int i;

  cairo_move_to (cr, cx + pts[0][0] * s, cy + pts[0][1] * s);
  for (i = 1; i < (int) G_N_ELEMENTS (pts); i++)
    cairo_line_to (cr, cx + pts[i][0] * s, cy + pts[i][1] * s);
  cairo_close_path (cr);
}

void
profile_icon_draw (cairo_t *cr,
                   int size,
                   const char *profile_id)
{
  Rgb color;
  double cx;
  double cy;
  double radius;

  if (size < 8)
    size = 8;

  cx = size / 2.0;
  cy = size / 2.0;
  radius = size * 0.46;
  color = profile_color (profile_id);

  cairo_arc (cr, cx, cy, radius, 0, G_PI * 2);
  cairo_set_source_rgb (cr, color.r, color.g, color.b);
  cairo_fill (cr);

  bolt_path (cr, cx, cy + size * 0.02, radius * 0.72);
  cairo_set_source_rgb (cr, 1, 1, 1);
  cairo_fill (cr);
}

cairo_surface_t *
profile_icon_surface (int size,
                      int scale,
                      const char *profile_id)
{
  cairo_surface_t *surface;
  cairo_t *cr;

  if (size < 8)
    size = 8;
  if (scale < 1)
    scale = 1;

  surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, size * scale, size * scale);
  cairo_surface_set_device_scale (surface, scale, scale);
  cr = cairo_create (surface);
  profile_icon_draw (cr, size, profile_id);
  cairo_destroy (cr);
  return surface;
}
