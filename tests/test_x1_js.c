/* The text tokenizer and the small text command interpreter of main/js_init.c, with the light
 * class of main/js_class_light_get_peer.c.
 *
 * The expected values come from the original code of both files and from the statement
 * formats the light editor writes (main/db_light_write.c):
 *   "light.setColor(%2d, %7.3ff, %7.3ff, %7.3ff);\n"
 *   "light.setDirection2(%2d, %7.3ff, %7.3ff, %7.3ff);\n"
 *   "Stage.setColor(%1.3ff, %1.3ff, %1.3ff);\n"
 * The game's files hold no such text: the editor wrote them to the development host. The test
 * needs no pack.
 *
 * The stand-ins below are weak, so that a build that links the real functions takes those:
 * the allocation from a resource arena, the light block of the current studio and the
 * light editor's update of the lights. */
#include "main/js_init.h"
#include "main/rsrc.h"
#include "main/xgl_studio.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

#define CHECK_STR(actual, expected)                                                                                    \
    do {                                                                                                               \
        const char *actual_text = (actual);                                                                            \
        checks++;                                                                                                      \
        if (actual_text == 0 || strcmp(actual_text, (expected)) != 0) {                                                \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is \"%s\", expected \"%s\"\n", __LINE__, #actual,                               \
                   actual_text ? actual_text : "(null)", (expected));                                                  \
        }                                                                                                              \
    } while (0)

#define CHECK_FLOAT(actual, expected)                                                                                  \
    do {                                                                                                               \
        float actual_value = (actual);                                                                                 \
        float expected_value = (expected);                                                                             \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %g, expected %g\n", __LINE__, #actual, (double)actual_value,                 \
                   (double)expected_value);                                                                            \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins ---- */
static int light_updates;
static StudioLight studio_light;
static RsrcManager arena_record;
static unsigned allocation_sizes[8];
static void *allocation_blocks[8];
static int allocation_count;

__attribute__((weak)) void x1_initLight2(void) {
    light_updates++;
}

__attribute__((weak)) void x1_xglStudioGetLight(StudioLight **light_out) {
    *light_out = &studio_light;
}

/* Zeroed bytes, as the arena gives them. */
__attribute__((weak)) void *x1_RSRC_alloc(RsrcManager *manager, u32 size, int key) {
    void *block = calloc(1, size ? size : 1);

    (void)key;
    if (manager == &arena_record && allocation_count < 8) {
        allocation_sizes[allocation_count] = size;
        allocation_blocks[allocation_count] = block;
        allocation_count++;
    }
    return block;
}

static void release_allocations(void) {
    while (allocation_count > 0)
        free(allocation_blocks[--allocation_count]);
}

/* ---- A test class ---- */
static RsrcManager *arena = &arena_record;

static int unit_peers[4];
static int unit_class_peer;
static int gadget_peer;
static int last_peer_index = -100;

static void *unit_get_peer(int index) {
    last_peer_index = index;
    if (index == -1)
        return &unit_class_peer;
    if (index >= 0 && index < 4)
        return &unit_peers[index];
    return 0;
}

static void *gadget_get_peer(int index) {
    (void)index;
    return &gadget_peer;
}

static int move_calls;
static int name_calls;
static JSCallArguments move_arguments;
static JSCallArguments name_arguments;
static char name_text[64];
static char move_arguments_text[64];
static char last_text[64];
static char raw_text[64];

static int unit_move(JSCallArguments *arguments) {
    move_calls++;
    move_arguments = *arguments;
    /* Text arguments point into the interpreter's line, which lives only during the call. */
    if (arguments->count == 8 && arguments->type[7] == 0 && arguments->value[7].string)
        snprintf(last_text, sizeof(last_text), "%s", arguments->value[7].string);
    if (arguments->count > 2 && arguments->type[2] == JS_ARGUMENT_STRING)
        snprintf(move_arguments_text, sizeof(move_arguments_text), "%s", arguments->value[2].string);
    if (arguments->count > 0 && arguments->type[0] == 0 && arguments->value[0].string)
        snprintf(raw_text, sizeof(raw_text), "%s", arguments->value[0].string);
    return 0;
}

static int unit_name(JSCallArguments *arguments) {
    name_calls++;
    name_arguments = *arguments;
    if (arguments->count > 0 && arguments->type[0] == JS_ARGUMENT_STRING)
        snprintf(name_text, sizeof(name_text), "%s", arguments->value[0].string);
    return 0;
}

/* Runs a text with a line end behind it, as the light editor writes its lines: a statement
 * that ends at the very end of the text is not run (see run_exact). */
static void run(const char *text) {
    char buffer[4096];
    size_t length = strlen(text);

    memcpy(buffer, text, length);
    buffer[length++] = '\n';
    buffer[length] = 0;
    x1_JS_exec(buffer, buffer + length);
}

static void run_exact(const char *text) {
    char buffer[4096];
    size_t length = strlen(text);

    memcpy(buffer, text, length + 1);
    x1_JS_exec(buffer, buffer + length);
}

/* ---- The tokenizer ---- */
static void test_tokenizer(void) {
    char text[128];
    char *token;

    /* Each token ends at a delimiter, which becomes the token type. */
    strcpy(text, "alpha.beta(gamma,delta)");
    token = x1_STR_tokenGetNext(text, ".(),");
    CHECK_STR(token, "alpha");
    CHECK_INT(x1_STR_tokenGetType(), '.');
    token = x1_STR_tokenGetNext(0, ".(),");
    CHECK_STR(token, "beta");
    CHECK_INT(x1_STR_tokenGetType(), '(');
    token = x1_STR_tokenGetNext(0, ".(),");
    CHECK_STR(token, "gamma");
    CHECK_INT(x1_STR_tokenGetType(), ',');
    token = x1_STR_tokenGetNext(0, ".(),");
    CHECK_STR(token, "delta");
    CHECK_INT(x1_STR_tokenGetType(), ')');
    CHECK(x1_STR_tokenGetNext(0, ".(),") == 0);
    /* The type keeps the last delimiter. */
    CHECK_INT(x1_STR_tokenGetType(), ')');

    /* The delimiters of one call do not bind the next. */
    strcpy(text, "one two,three");
    CHECK_STR(x1_STR_tokenGetNext(text, " "), "one");
    CHECK_INT(x1_STR_tokenGetType(), ' ');
    CHECK_STR(x1_STR_tokenGetNext(0, ","), "two");
    CHECK_INT(x1_STR_tokenGetType(), ',');
    /* The rest of the text without a delimiter is the last token. */
    CHECK_STR(x1_STR_tokenGetNext(0, ","), "three");
    CHECK(x1_STR_tokenGetNext(0, ",") == 0);

    /* A '.' or a '-' inside a number is not a delimiter, nor are the letters a to f behind
     * the digits (the float suffix and hexadecimal digits). */
    strcpy(text, "x.1.5f.-2.25.0x1F.y");
    CHECK_STR(x1_STR_tokenGetNext(text, "."), "x");
    /* The number runs up to the 'x', which is only part of a number right behind a leading
     * zero, and the next digit starts a number again that takes the last '.' with it. */
    CHECK_STR(x1_STR_tokenGetNext(0, "."), "1.5f.-2.25.0x1F.y");
    CHECK(x1_STR_tokenGetNext(0, ".") == 0);
    strcpy(text, "a,12,-7,3.25f,0x1F,z");
    CHECK_STR(x1_STR_tokenGetNext(text, ",."), "a");
    CHECK_STR(x1_STR_tokenGetNext(0, ",."), "12");
    CHECK_STR(x1_STR_tokenGetNext(0, ",."), "-7");
    CHECK_STR(x1_STR_tokenGetNext(0, ",."), "3.25f");
    CHECK_STR(x1_STR_tokenGetNext(0, ",."), "0x1F");
    CHECK_STR(x1_STR_tokenGetNext(0, ",."), "z");
    /* A '-' that is not in front of a digit is an ordinary character. */
    strcpy(text, "a-b.c");
    CHECK_STR(x1_STR_tokenGetNext(text, "."), "a-b");

    /* A quoted text hides its delimiters. */
    strcpy(text, "say(\"a,b(c)\",next)");
    CHECK_STR(x1_STR_tokenGetNext(text, "(),"), "say");
    CHECK_STR(x1_STR_tokenGetNext(0, "(),"), "\"a,b(c)\"");
    CHECK_INT(x1_STR_tokenGetType(), ',');
    CHECK_STR(x1_STR_tokenGetNext(0, "(),"), "next");
    CHECK_INT(x1_STR_tokenGetType(), ')');

    /* Neighbouring delimiters give empty tokens. */
    strcpy(text, "f()x");
    CHECK_STR(x1_STR_tokenGetNext(text, "()"), "f");
    CHECK_STR(x1_STR_tokenGetNext(0, "()"), "");
    CHECK_INT(x1_STR_tokenGetType(), ')');
    CHECK_STR(x1_STR_tokenGetNext(0, "()"), "x");

    /* Without delimiters the whole text is one token. */
    strcpy(text, "whole text");
    CHECK_STR(x1_STR_tokenGetNext(text, 0), "whole text");
    CHECK(x1_STR_tokenGetNext(0, 0) == 0);
    /* An empty text has no token. */
    text[0] = 0;
    CHECK(x1_STR_tokenGetNext(text, ",") == 0);
    /* The original's quirks: a text that is only a number, and a text that ends inside a
     * quoted text, give no token. */
    strcpy(text, "12");
    CHECK(x1_STR_tokenGetNext(text, ",") == 0);
    strcpy(text, "a12");
    CHECK_STR(x1_STR_tokenGetNext(text, ","), "a12");
    strcpy(text, "\"open");
    CHECK(x1_STR_tokenGetNext(text, ",") == 0);
}

/* ---- Classes, methods and calls ---- */
static void test_interpreter(void) {
    JSClassRecord *unit;
    JSClassRecord *gadget;
    JSLookupEntry *entry;
    int i;

    x1_JS_init(arena, 4, 2);
    CHECK(x1_primitive != 0 && x1_classes != 0);
    CHECK_INT(x1_numPrimitive, 0);
    CHECK_INT(x1_numClass, 0);
    /* The tables come from the arena, with the real size of their records. */
    CHECK_INT(allocation_count, 2);
    CHECK(allocation_blocks[0] == (void *)x1_primitive && allocation_blocks[1] == (void *)x1_classes);
    CHECK_INT(allocation_sizes[0], 4 * sizeof(JSPrimitive));
    CHECK_INT(allocation_sizes[1], 2 * sizeof(JSClassRecord));

    unit = x1_JS_loadClass("unit");
    CHECK(unit == &x1_classes[0]);
    CHECK_INT(x1_numClass, 1);
    CHECK_INT(x1_numPrimitive, 1);
    CHECK_INT(x1_primitive[0].type, JS_ENTRY_CLASS);
    CHECK(x1_primitive[0].data.class_record == unit);
    x1_JS_classSetup(unit, unit_get_peer);
    x1_JS_classAddMethod(unit, "move", unit_move);
    x1_JS_classAddMethod(unit, "name", unit_name);
    CHECK_INT(unit->method_count, 2);
    CHECK_INT(unit->methods[1].type, JS_ENTRY_METHOD);
    CHECK(unit->methods[1].data.callback == unit_name);
    CHECK_INT(x1_JS_loadConstInteger("FAST", 77), 0);
    gadget = x1_JS_loadClass("gadget");
    x1_JS_classSetup(gadget, gadget_get_peer);
    CHECK_INT(x1_numPrimitive, 3);

    /* Names, then literals by their first characters. */
    entry = x1_JS_findObject("unit", x1_primitive, x1_numPrimitive);
    CHECK(entry == &x1_primitive[0]);
    CHECK_INT(x1_JS_findObject("12", x1_primitive, x1_numPrimitive)->type, JS_ENTRY_INTEGER);
    CHECK_INT(x1_JS_findObject("-3", x1_primitive, x1_numPrimitive)->type, JS_ENTRY_INTEGER);
    CHECK_INT(x1_JS_findObject("1.5f", x1_primitive, x1_numPrimitive)->type, JS_ENTRY_FLOAT);
    CHECK_INT(x1_JS_findObject("\"x\"", x1_primitive, x1_numPrimitive)->type, JS_ENTRY_STRING);
    CHECK(x1_JS_findObject("nothing", x1_primitive, x1_numPrimitive) == 0);
    CHECK(x1_JS_findObject("-", x1_primitive, x1_numPrimitive) == 0);
    CHECK(x1_JS_findObject("move", unit->methods, unit->method_count) == &unit->methods[0]);

    /* Integer, float, quoted text, named constant, objects, integer. An object needs an
     * index or a '.' behind the class name: a bare class name stays a raw text (type 0). */
    run("unit.move(5, -2.5f, \"hello world\", FAST, gadget[0], unit[2], -12, gadget);");
    CHECK_INT(move_calls, 1);
    CHECK_INT(move_arguments.count, 8);
    CHECK_INT(move_arguments.type[7], 0);
    CHECK_STR(last_text, "gadget");
    CHECK(move_arguments.receiver == &unit_class_peer);
    CHECK_INT(move_arguments.type[0], JS_ARGUMENT_INTEGER);
    CHECK_INT(move_arguments.value[0].integer, 5);
    CHECK_INT(move_arguments.type[1], JS_ARGUMENT_FLOAT);
    CHECK_FLOAT(move_arguments.value[1].floating, -2.5f);
    CHECK_INT(move_arguments.type[2], JS_ARGUMENT_STRING);
    /* The original's trim ends a text at its first blank, also inside quotes. */
    CHECK_STR(move_arguments_text, "hello");
    CHECK_INT(move_arguments.type[3], JS_ARGUMENT_INTEGER);
    CHECK_INT(move_arguments.value[3].integer, 77);
    CHECK_INT(move_arguments.type[4], JS_ARGUMENT_OBJECT);
    CHECK(move_arguments.value[4].object == &gadget_peer);
    CHECK_INT(move_arguments.type[5], JS_ARGUMENT_OBJECT);
    CHECK(move_arguments.value[5].object == &unit_peers[2]);
    CHECK_INT(move_arguments.type[6], JS_ARGUMENT_INTEGER);
    CHECK_INT(move_arguments.value[6].integer, -12);

    /* The receiver with an index, a quoted text with delimiters inside, two statements,
     * comments of both kinds, blank lines. */
    run("// a comment; with a semicolon\n"
        "# another one\n"
        "\n"
        "  unit[3].name(\"a,b(c)\");\n"
        "unit[1].move( 9 ); // behind a statement\n");
    CHECK_INT(name_calls, 1);
    CHECK(name_arguments.receiver == &unit_peers[3]);
    CHECK_INT(name_arguments.count, 1);
    CHECK_STR(name_text, "a,b(c)");
    CHECK_INT(move_calls, 2);
    CHECK(move_arguments.receiver == &unit_peers[1]);
    CHECK_INT(move_arguments.count, 1);
    CHECK_INT(move_arguments.value[0].integer, 9);
    /* A receiver index outside the class: the peer function decides. */
    run("unit[9].move(1);");
    CHECK_INT(move_calls, 3);
    CHECK_INT(last_peer_index, 9);
    CHECK(move_arguments.receiver == 0);

    /* No arguments, and a text that names nothing known (type 0, the raw text). */
    run("unit.move();");
    CHECK_INT(move_calls, 4);
    CHECK_INT(move_arguments.count, 0);
    run("unit.move(somewhere);");
    CHECK_INT(move_calls, 5);
    CHECK_INT(move_arguments.count, 1);
    CHECK_INT(move_arguments.type[0], 0);
    CHECK_STR(raw_text, "somewhere");
    /* A class name with a '.' is the class's own peer (index -1). */
    run("unit.move(unit.x);");
    CHECK_INT(move_arguments.type[0], JS_ARGUMENT_OBJECT);
    CHECK(move_arguments.value[0].object == &unit_class_peer);
    move_calls = 5;
    /* The original's quirk: a statement that reaches the end of the text is not run, with
     * or without its ';'. */
    run("unit.move(4)");
    CHECK_INT(move_calls, 5);
    run_exact("unit.move(1); unit.move(2);");
    CHECK_INT(move_calls, 6);
    CHECK_INT(move_arguments.value[0].integer, 1);

    /* Unknown class, unknown method, a number as the method, a broken index, no method. */
    run("nobody.move(1);");
    run("unit.fly(1);");
    run("unit.5(1);");
    run("unit[x].move(1);");
    run("unit[1.5].move(1);");
    run("unit;");
    run("unit(1);");
    run(";;;");
    run("");
    CHECK_INT(move_calls, 6);
    CHECK_INT(name_calls, 1);
    /* The interpreter still works behind them, also in one text. */
    run("nobody.move(1); unit.fly(2); unit.move(3);");
    CHECK_INT(move_calls, 7);
    CHECK_INT(move_arguments.value[0].integer, 3);

    /* Eight arguments fit. The original had no limit: further ones are dropped here. */
    run("unit.move(1,2,3,4,5,6,7,8);");
    CHECK_INT(move_arguments.count, 8);
    CHECK_INT(move_arguments.value[7].integer, 8);
    CHECK(move_arguments.receiver == &unit_class_peer);
    run("unit[2].move(1,2,3,4,5,6,7,8,9,10,11);");
    CHECK_INT(move_calls, 9);
    CHECK_INT(move_arguments.count, 8);
    CHECK_INT(move_arguments.value[7].integer, 8);
    CHECK(move_arguments.receiver == &unit_peers[2]);

    /* Limits of the tables: two classes, four primitives, eight methods a class. */
    CHECK(x1_JS_loadClass("third") == 0);
    CHECK_INT(x1_numClass, 2);
    CHECK_INT(x1_numPrimitive, 3);
    CHECK_INT(x1_JS_loadConstInteger("SLOW", 1), 0);
    CHECK_INT(x1_JS_loadConstInteger("OVER", 2), 1);
    CHECK_INT(x1_numPrimitive, 4);
    for (i = 0; i < 12; i++)
        x1_JS_classAddMethod(gadget, "method", unit_move);
    CHECK_INT(gadget->method_count, JS_METHOD_CAPACITY);
    x1_JS_classSetup(0, unit_get_peer);
    x1_JS_classAddMethod(0, "method", unit_move);
    /* A statement longer than the line buffer is cut, not written past it. */
    {
        static char long_text[3000];
        memset(long_text, 'k', sizeof(long_text) - 1);
        memcpy(long_text, "unit.move(", 10);
        memcpy(long_text + sizeof(long_text) - 3, ");", 2);
        run(long_text);
        CHECK_INT(move_calls, 10);
        CHECK_INT(move_arguments.count, 1);
        CHECK_INT(move_arguments.type[0], 0);
    }

    /* A new init empties the tables. */
    release_allocations();
    x1_JS_init(arena, 0x40, 8);
    CHECK_INT(x1_numClass, 0);
    CHECK_INT(x1_numPrimitive, 0);
    run("unit.move(1);");
    CHECK_INT(move_calls, 10);
}

/* ---- The light class on a text in the light editor's format ---- */
static void test_light_class(void) {
    JSClassRecord *light_class;
    StudioLight *light;
    char text[1024];
    int length = 0;

    /* The registration of script.c initJS. */
    release_allocations();
    x1_JS_init(arena, 0x40, 8);
    light_class = x1_JS_loadClass("light");
    x1_JS_classSetup(light_class, x1_JS_classLight_getPeer);
    x1_JS_classAddMethod(light_class, "setColor", x1_JS_classLight_setColor);
    x1_JS_classAddMethod(light_class, "setDirection2", x1_JS_classLight_setDirection2);
    CHECK_STR((const char *)x1_JS_classLight_getPeer(-1), "light");
    CHECK(x1_JS_classLight_getPeer(0) == 0);

    x1_xglStudioGetLight(&light);
    memset(light, 0, sizeof(*light));

    length += sprintf(text + length, "// light file\n");
    length += sprintf(text + length, "light.setColor(%2d, %7.3ff, %7.3ff, %7.3ff);\n", 0, 0.25, 0.5, 0.125);
    length += sprintf(text + length, "light.setColor(%2d, %7.3ff, %7.3ff, %7.3ff);\n", 1, 1.0, 0.75, 0.5);
    length += sprintf(text + length, "light.setDirection2(%2d, %7.3ff, %7.3ff, %7.3ff);\n", 1, -0.5, 0.25, -1.0);
    length += sprintf(text + length, "light.setColor(%2d, %7.3ff, %7.3ff, %7.3ff);\n", 3, 0.0, 2.0, 0.375);
    length += sprintf(text + length, "light.setDirection2(%2d, %7.3ff, %7.3ff, %7.3ff);\n", 3, 0.0, -0.75, 0.625);
    /* The editor also writes a class that the game never registered. */
    length += sprintf(text + length, "Stage.setColor(%1.3ff, %1.3ff, %1.3ff);\n", 0.1, 0.2, 0.3);
    /* Integer components count from 0 to 255. */
    length += sprintf(text + length, "light.setColor(2, 255, 51, 0);\n");
    /* Unknown lights change nothing. */
    length += sprintf(text + length, "light.setColor(4, 9.0f, 9.0f, 9.0f);\n");
    length += sprintf(text + length, "light.setDirection2(0, 9.0f, 9.0f, 9.0f);\n");
    light_updates = 0;
    x1_JS_exec(text, text + length);

    CHECK_FLOAT(light->ambient_color.x, 0.25f);
    CHECK_FLOAT(light->ambient_color.y, 0.5f);
    CHECK_FLOAT(light->ambient_color.z, 0.125f);
    CHECK_FLOAT(light->lights[0].color.x, 1.0f);
    CHECK_FLOAT(light->lights[0].color.y, 0.75f);
    CHECK_FLOAT(light->lights[0].color.z, 0.5f);
    CHECK_FLOAT(light->lights[0].direction.x, -0.5f);
    CHECK_FLOAT(light->lights[0].direction.y, 0.25f);
    CHECK_FLOAT(light->lights[0].direction.z, -1.0f);
    CHECK_FLOAT(light->lights[1].color.x, 1.0f);
    {
        volatile float numerator = 51.0f;
        volatile float denominator = 255.0f;
        CHECK_FLOAT(light->lights[1].color.y, numerator / denominator);
    }
    CHECK_FLOAT(light->lights[1].color.z, 0.0f);
    CHECK_FLOAT(light->lights[1].direction.x, 0.0f);
    CHECK_FLOAT(light->lights[2].color.x, 0.0f);
    CHECK_FLOAT(light->lights[2].color.y, 2.0f);
    CHECK_FLOAT(light->lights[2].color.z, 0.375f);
    CHECK_FLOAT(light->lights[2].direction.y, -0.75f);
    CHECK_FLOAT(light->lights[2].direction.z, 0.625f);
    /* The stand-in counts the six accepted calls. With the real initLight2 it stays 0. */
    printf("light text of %d bytes run, %d light updates through the stand-in\n", length, light_updates);
    CHECK(light_updates == 6 || light_updates == 0);
    release_allocations();
}

int main(void) {
    zrt_float_mode_enter();
    test_tokenizer();
    test_interpreter();
    test_light_class();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
