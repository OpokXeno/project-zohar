/* The few drawing helpers that give the in-game settings page one look: page titles, section
 * headings and muted text at a reading measure. They draw with Dear ImGui inside a window the caller has begun, and take their sizes
 * from the current font, so that a larger interface font scales them all. */
#ifndef ZOHAR_APP_UI_WIDGETS_H
#define ZOHAR_APP_UI_WIDGETS_H

#include <imgui.h>

/* The steps of the spacing scale, in multiples of 4 units. */
const float kUiSpaceSmall = 4.0f;
const float kUiSpace = 8.0f;
const float kUiSpaceGroup = 16.0f;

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

/* A fold: a heading with an arrow that opens what follows, as ImGui::TreeNodeEx. Its hover box
 * has room around the label, and the arrow lines up with the text of the column, the box spilling
 * to its left. Returns whether it is open; then call ImGui::TreePop after its content
 * unless extra has ImGuiTreeNodeFlags_NoTreePushOnOpen. */
bool ui_fold(const char *label, ImGuiTreeNodeFlags extra = 0);

/* A secondary button inside a row or a line of text: smaller than a button, still with room
 * around its label. Same arguments as ImGui::SmallButton. */
bool ui_small_button(const char *label);
/* The width a button with this label takes. */
float ui_button_width(const char *label);

#endif
