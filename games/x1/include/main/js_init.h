#ifndef INCLUDE_MAIN_JS_INIT_H
#define INCLUDE_MAIN_JS_INIT_H

/*
 * The text tokenizer (STR_token*) and the small text command interpreter built on it ("JS",
 * unrelated to the Java machine). A text is a list of statements ending in ';' with '//' and
 * '#' comments. A statement names a class, an optional object index in brackets, a method and
 * its arguments: light.setColor(1, 0.5f, 0.5f, 0.5f);
 */

struct RsrcManager;

/* JSLookupEntry.type: what a primitive, class or method entry stands for. */
enum {
    JS_ENTRY_CONSTANT_INTEGER = 1,
    JS_ENTRY_CONSTANT_FLOAT = 2,
    JS_ENTRY_INTEGER = 3,
    JS_ENTRY_FLOAT = 4,
    JS_ENTRY_STRING = 5,
    JS_ENTRY_CLASS = 7,
    JS_ENTRY_METHOD = 8
};

/* JSCallArguments.type[]: the kind of each argument handed to a native method. Type 0 is a
 * text that matched nothing, with the text in value.string. */
enum { JS_ARGUMENT_INTEGER = 3, JS_ARGUMENT_FLOAT = 4, JS_ARGUMENT_STRING = 5, JS_ARGUMENT_OBJECT = 6 };

#define JS_ARGUMENT_CAPACITY 8
#define JS_METHOD_CAPACITY 8

typedef union JSArgumentValue {
    int integer;
    float floating;
    char *string;
    void *object;
} JSArgumentValue;

/*
 * What a native method receives. The original kept the receiver's peer in the last type slot,
 * where an eighth argument's type overwrote it. Here it has a member of its own.
 */
typedef struct JSCallArguments {
    int count;
    int type[JS_ARGUMENT_CAPACITY];
    void *receiver;
    JSArgumentValue value[JS_ARGUMENT_CAPACITY];
} JSCallArguments;

typedef struct JSClassRecord JSClassRecord;

/* Resolves an object index of a class to its peer. The index is -1 when the text gives none. */
typedef void *(*JSGetPeer)(int index);

/* A native method. The interpreter ignores the result. */
typedef int (*JSMethodCallback)(JSCallArguments *arguments);

typedef union JSLookupData {
    int integer;
    float floating;
    JSClassRecord *class_record;
    JSMethodCallback callback;
} JSLookupData;

/* One named entry: a constant, a class or a method. The three unnamed entries that stand for
 * integer, float and string literals have no name. */
typedef struct JSLookupEntry {
    int type;
    const char *name;
    JSLookupData data;
} JSLookupEntry;

typedef JSLookupEntry JSPrimitive;
typedef JSLookupEntry JSMethodEntry;

struct JSClassRecord {
    const char *name;
    JSGetPeer get_peer;
    int method_count;
    JSMethodEntry methods[JS_METHOD_CAPACITY];
};

extern JSPrimitive *x1_primitive;
extern int x1_numPrimitive;
extern JSClassRecord *x1_classes;
extern int x1_numClass;

/* Allocates the tables from a resource arena. Every class also takes one primitive entry. */
extern void x1_JS_init(struct RsrcManager *heap, int primitiveCapacity, int classCapacity);
/* Returns the new class record, or 0 when a table is full or absent. */
extern JSClassRecord *x1_JS_loadClass(const char *class_name);
/* Names an integer constant. Returns 0, or 1 when the table is full or absent. */
extern int x1_JS_loadConstInteger(const char *name, int value);
extern void x1_JS_classSetup(JSClassRecord *js_class, JSGetPeer get_peer);
extern void x1_JS_classAddMethod(JSClassRecord *js_class, const char *method_name, JSMethodCallback callback);
extern JSLookupEntry *x1_JS_findObject(const char *name, JSLookupEntry *entries, int entry_count);
extern int x1_JS_callMethod(JSClassRecord *class_record, int token_type);
extern int x1_JS_checkArgs(JSCallArguments *arguments, int argument_count, char **argument_names);
extern void x1_JS_exec(char *source, char *limit);

extern char *x1_STR_tokenGetNext(char *text, const char *delimiters);
extern int x1_STR_tokenGetType(void);

/* The light class (js_class_light_get_peer.c). */
extern void *x1_JS_classLight_getPeer(int identifier);
extern int x1_JS_classLight_setColor(JSCallArguments *arguments);
extern int x1_JS_classLight_setDirection2(JSCallArguments *arguments);

#endif /* INCLUDE_MAIN_JS_INIT_H */
