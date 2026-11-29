/* The few drawing helpers that give the launcher and the settings view one look: page titles,
 * section headings, the primary button of a page, muted text at a reading measure and the colours
 * of states. They draw with Dear ImGui inside a window the caller has begun, and take their sizes
 * from the current font, so that a larger interface font scales them all. */
#ifndef ZOHAR_APP_UI_WIDGETS_H
#define ZOHAR_APP_UI_WIDGETS_H

#include <imgui.h>

/* The steps of the spacing scale, in multiples of 4 units. */
const float kUiSpaceSmall = 4.0f;
const float kUiSpace = 8.0f;
const float kUiSpaceGroup = 16.0f;
const float kUiSpaceSection = 24.0f;

/* The colours of states, the same on every page. */
ImVec4 ui_color_ok();      /* done, converted */
ImVec4 ui_color_warning(); /* waits, missing, a conflict */
ImVec4 ui_color_accent();  /* the primary action, a changed setting */

/* The width of a comfortable line of reading text, about 75 characters of the current font, or
 * the room left when that is less. */
float ui_reading_width();

/* The title of a page, larger than the text, with room under it. */
void ui_page_title(const char *text);
/* A section's heading: more room above than below, in the text colour, over a faint rule. */
void ui_heading(const char *text);
/* Muted text wrapped at the reading width: explanations, metadata, empty states. */
void ui_muted(const char *text);
/* Text wrapped at the reading width in the text colour. */
void ui_wrapped(const char *text);
/* Text wrapped at the reading width in the given colour. */
void ui_colored(const ImVec4 &color, const char *text);

/* The page's primary action: filled with the accent colour. Same arguments as ImGui::Button. */
bool ui_primary_button(const char *label, const ImVec2 &size = ImVec2(0.0f, 0.0f));
/* The width a button with this label takes. */
float ui_button_width(const char *label);

#endif
