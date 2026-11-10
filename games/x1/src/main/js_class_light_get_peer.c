#include "common.h"
#include "shared.h"
#include "main/xgl_studio.h"
#include "main/js_init.h"

/* The first argument: 0 selects the ambient colour, 1..3 the directional lights. */
#define JS_LIGHT_AMBIENT 0
#define JS_LIGHT_COUNT 3

/*
 * Both methods take (light, x, y, z). The light is read as an integer and the
 * three components as integers or floats, whatever the text held: the original
 * read the argument block at fixed offsets without looking at the count or at
 * the types, apart from the type of the first component, which says whether the
 * colour is given as integers (0..255).
 */
enum { JS_LIGHT_ARGUMENT_LIGHT, JS_LIGHT_ARGUMENT_COMPONENTS };

extern char x1_jsClassLightGetPeerLightClassName[];

extern void x1_initLight2(void);

char x1_jsClassLightGetPeerLightClassName[8] = "light";

/* Returns the light class name for identifier -1, or 0 for any other identifier. */
void *x1_JS_classLight_getPeer(int identifier) {
    if (identifier == -1)
        return x1_jsClassLightGetPeerLightClassName;
    return 0;
}

/*
 * Sets the color of the light the first argument selects (0 for ambient, 1..3 for directional),
 * converting integer components from 0..255, then calls initLight2. Returns 1 for an
 * unknown light number, else 0.
 */
int x1_JS_classLight_setColor(JSCallArguments *arguments) {
    StudioLight *studio;
    Vector4 *destination;
    int light;
    JSArgumentValue *color = &arguments->value[JS_LIGHT_ARGUMENT_COMPONENTS];

    x1_xglStudioGetLight(&studio);
    light = arguments->value[JS_LIGHT_ARGUMENT_LIGHT].integer;
    if (light == JS_LIGHT_AMBIENT)
        destination = &studio->ambient_color;
    else if ((unsigned int)(light - 1) < JS_LIGHT_COUNT)
        destination = &studio->lights[light - 1].color;
    else
        return 1;

    if (arguments->type[JS_LIGHT_ARGUMENT_COMPONENTS] == JS_ARGUMENT_INTEGER) {
        destination->x = (float)color[0].integer / 255.0f;
        destination->y = (float)color[1].integer / 255.0f;
        destination->z = (float)color[2].integer / 255.0f;
    } else {
        destination->x = color[0].floating;
        destination->y = color[1].floating;
        destination->z = color[2].floating;
    }
    x1_initLight2();
    return 0;
}

/*
 * Sets the direction of the directional light the first argument selects from the three float components,
 * then calls initLight2. Returns 1 for an unknown light number, else 0.
 */
int x1_JS_classLight_setDirection2(JSCallArguments *arguments) {
    StudioLight *studio;
    Vector4 *destination;
    int light;
    JSArgumentValue *direction = &arguments->value[JS_LIGHT_ARGUMENT_COMPONENTS];

    x1_xglStudioGetLight(&studio);
    light = arguments->value[JS_LIGHT_ARGUMENT_LIGHT].integer;
    if ((unsigned int)(light - 1) < JS_LIGHT_COUNT)
        destination = &studio->lights[light - 1].direction;
    else
        return 1;

    destination->x = direction[0].floating;
    destination->y = direction[1].floating;
    destination->z = direction[2].floating;
    x1_initLight2();
    return 0;
}
