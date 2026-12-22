#pragma once

#include <cairo.h>

/* Draw at the cairo origin, in a size-by-size square, using logical pixels. */
void profile_icon_draw (cairo_t *cr,
                        int size,
                        const char *profile_id);

/* Logical-pixel icon. scale is the widget scale factor (1, 2, ...). */
cairo_surface_t *profile_icon_surface (int size,
                                        int scale,
                                        const char *profile_id);

const char *profile_display_name (const char *profile_id);

/* Sav, Bal, or Per. Empty when the profile is unknown. */
const char *profile_abbrev (const char *profile_id);
