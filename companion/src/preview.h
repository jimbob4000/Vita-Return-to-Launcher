/* What a PS menu theme looks like, drawn by the plugin's own code in a
 * thread of its own (a theme takes about half a second). */
#ifndef RTL_PREVIEW_H
#define RTL_PREVIEW_H
#include <stdint.h>

#define PREVIEW_W 480 /* half the screen */
#define PREVIEW_H 272

enum { PREVIEW_BUSY, PREVIEW_READY, PREVIEW_FAILED };

/* lang: the system language's number; circle: circle confirms. 0 when there
 * is no memory for it. */
int preview_start(int lang, int circle);
void preview_stop(void);
/* Asks for a theme's picture; the last one asked for counts. root: the
 * folder the theme's folder is in, or NULL for a built-in one (name "Full"
 * or "Minimal"). */
void preview_ask(const char *root, const char *name);
/* PREVIEW_READY: the picture asked for is in preview_pixels (PREVIEW_W wide,
 * A8B8G8R8) until the next preview_ask. PREVIEW_FAILED: preview_why says
 * why. */
int preview_state(void);
const uint32_t *preview_pixels(void);
const char *preview_why(void);

#endif
