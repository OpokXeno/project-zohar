#include "common.h"

#include "main/js_init.h"
#include "main/rsrc.h"

/* Sizes of the work buffers: one statement, one name. Longer texts are cut. */
#define JS_LINE_SIZE 1024
#define JS_NAME_SIZE 128

static char *STR_getLine(char *destination, int destination_size, char *source, char *limit);
static char *STR_trim(char *text);
static char *STR_trim2(char *text, int delimiter);
static char *STR_copyName(char *destination, const char *source);

static JSPrimitive js_type_int = {JS_ENTRY_INTEGER, 0, {0}};

static JSPrimitive js_type_float = {JS_ENTRY_FLOAT, 0, {0}};

static JSPrimitive js_type_string = {JS_ENTRY_STRING, 0, {0}};

char x1_jsTokenDelimiters[8] = ".[](),";

char x1_jsCallSeparators[8] = ",()";

char x1_jsArgumentDelimiters[8] = ".[]";

JSPrimitive *x1_primitive;

int x1_numClass;

JSClassRecord *x1_classes;

int x1_numPrimitive;

static char *tokenCurrent;

static char *tokenLimit;

static int tokenType;

static int primitiveCapacityLimit;

static int classCapacityLimit;

/* Resets the class/primitive tables and allocates their backing storage from
 * the caller's resource heap, sized for the requested primitive and class
 * capacities. The capacities are kept: the original did not check them. */
void x1_JS_init(struct RsrcManager *heap, int primitiveCapacity, int classCapacity) {
    x1_numClass = 0;
    x1_numPrimitive = 0;
    primitiveCapacityLimit = 0;
    classCapacityLimit = 0;
    x1_primitive = 0;
    x1_classes = 0;
    if (primitiveCapacity > 0) {
        x1_primitive = x1_RSRC_alloc(heap, (u32)primitiveCapacity * sizeof(JSPrimitive), 0);
    }
    if (classCapacity > 0) {
        x1_classes = x1_RSRC_alloc(heap, (u32)classCapacity * sizeof(JSClassRecord), 0);
    }
    if (x1_primitive != 0) {
        primitiveCapacityLimit = primitiveCapacity;
    }
    if (x1_classes != 0) {
        classCapacityLimit = classCapacity;
    }
}

/* Appends a class record and its class primitive entry, and returns the record.
 * Returns 0 when either table is full. */
JSClassRecord *x1_JS_loadClass(const char *class_name) {
    JSClassRecord *class_record;
    JSPrimitive *primitive_entry;

    if (x1_numClass >= classCapacityLimit || x1_numPrimitive >= primitiveCapacityLimit) {
        return 0;
    }
    class_record = &x1_classes[x1_numClass++];
    primitive_entry = &x1_primitive[x1_numPrimitive++];

    /* The original left the peer function and the method count to JS_classSetup. */
    class_record->name = class_name;
    class_record->get_peer = 0;
    class_record->method_count = 0;
    primitive_entry->type = JS_ENTRY_CLASS;
    primitive_entry->name = class_name;
    primitive_entry->data.class_record = class_record;
    return class_record;
}

/* Appends a named integer constant. An argument with that name becomes the integer value. */
int x1_JS_loadConstInteger(const char *name, int value) {
    JSPrimitive *primitive_entry;

    if (x1_numPrimitive >= primitiveCapacityLimit) {
        return 1;
    }
    primitive_entry = &x1_primitive[x1_numPrimitive++];
    primitive_entry->type = JS_ENTRY_CONSTANT_INTEGER;
    primitive_entry->name = name;
    primitive_entry->data.integer = value;
    return 0;
}

void x1_JS_classSetup(JSClassRecord *js_class, JSGetPeer get_peer) {
    if (js_class == 0) {
        return;
    }
    js_class->get_peer = get_peer;
    js_class->method_count = 0;
}

/* Appends a method. A ninth method of a class is refused. */
void x1_JS_classAddMethod(JSClassRecord *js_class, const char *method_name, JSMethodCallback callback) {
    JSMethodEntry *method_entry;

    if (js_class == 0 || js_class->method_count >= JS_METHOD_CAPACITY) {
        return;
    }
    method_entry = &js_class->methods[js_class->method_count++];
    method_entry->type = JS_ENTRY_METHOD;
    method_entry->name = method_name;
    method_entry->data.callback = callback;
}

/* The peer of an object of a class, 0 for a class without a peer function. */
static void *JS_getPeer(JSClassRecord *class_record, int peer_index) {
    if (class_record == 0 || class_record->get_peer == 0) {
        return 0;
    }
    return class_record->get_peer(peer_index);
}

/*
 * Finds name among the entry keys. Failing that, a numeric literal resolves
 * to the float or integer entry (float when it contains a '.'), and a
 * leading quote to the string entry. Returns 0 when nothing matches.
 */
JSLookupEntry *x1_JS_findObject(const char *name, JSLookupEntry *entries, int entry_count) {
    int index;
    char first;
    char next;

    for (index = 0; index < entry_count; index++, entries++) {
        if (entries->name != 0 && strcmp(entries->name, name) == 0) {
            return entries;
        }
    }

    first = name[0];
    next = name[1];
    if ((unsigned int)(first - '0') < 10u || (first == '-' && (unsigned int)(next - '0') < 10u)) {
        if (strchr(name, '.') != 0) {
            return &js_type_float;
        }
        return &js_type_int;
    }

    if (first == '"') {
        return &js_type_string;
    }
    return 0;
}

/*
 * Parses one method call from the token stream: an optional object index,
 * the method name and its arguments. Invokes the method's callback and
 * returns 1, or returns 0 when the call does not match the syntax.
 */
int x1_JS_callMethod(JSClassRecord *class_record, int token_type) {
    char object_name[JS_NAME_SIZE];
    JSCallArguments call_arguments;
    char *argument_names[JS_ARGUMENT_CAPACITY];
    char **argument_slots;
    int peer_index = -1;
    JSLookupEntry *entry = 0;
    char *token;
    int argument_count;
    int index;
    int parsed_token_type;

    /* Optional object index before the method name: name[index]. */
    if (token_type == '[') {
        token = x1_STR_tokenGetNext(0, x1_jsTokenDelimiters);
        parsed_token_type = x1_STR_tokenGetType();
        if (token == 0) {
            return 0;
        }
        token = STR_trim(STR_copyName(object_name, token));
        entry = x1_JS_findObject(token, x1_primitive, x1_numPrimitive);
        if (entry != 0) {
            if (parsed_token_type == ']') {
                if (entry->type == JS_ENTRY_INTEGER) {
                    peer_index = atoi(token);
                } else {
                    return 0;
                }
            } else {
                return 0;
            }
        } else {
            return 0;
        }
        x1_STR_tokenGetNext(0, x1_jsTokenDelimiters);
        token_type = x1_STR_tokenGetType();
    }
    if (token_type != '.') {
        return 0;
    }
    argument_count = 0;
    argument_slots = argument_names;
    for (index = JS_ARGUMENT_CAPACITY - 1; index >= 0; index--) {
        argument_slots[index] = 0;
    }
    token = x1_STR_tokenGetNext(0, x1_jsTokenDelimiters);
    parsed_token_type = x1_STR_tokenGetType();
    if (token == 0) {
        return 0;
    }
    token = STR_trim(STR_copyName(object_name, token));
    entry = 0;
    if (class_record != 0) {
        entry = x1_JS_findObject(token, class_record->methods, class_record->method_count);
    }
    /* Collect the comma-separated arguments inside the parentheses. */
    if (parsed_token_type == '(') {
        do {
            token = x1_STR_tokenGetNext(0, x1_jsCallSeparators);
            parsed_token_type = x1_STR_tokenGetType();
            if (token == 0) {
                break;
            }
            /* The original had no limit. Arguments past the eighth are dropped here. */
            if (token[0] != '\0' && argument_count < JS_ARGUMENT_CAPACITY) {
                argument_slots[argument_count] = token;
                argument_count++;
            }
        } while (parsed_token_type != ')');
    }
    memset(&call_arguments, 0, sizeof(call_arguments));
    call_arguments.receiver = JS_getPeer(class_record, peer_index);
    x1_JS_checkArgs(&call_arguments, argument_count, argument_slots);
    /* An unknown method name finds no entry. The original read the callback through the
     * empty result. A number or a quoted text as the method name finds a literal entry,
     * which has no callback. */
    if (entry != 0 && entry->data.callback != 0) {
        entry->data.callback(&call_arguments);
    }
    return 1;
}

/*
 * Classifies each argument string (type and value into call_arguments) as a
 * primitive, a class with an optional index, or a plain string. Stores
 * argument_count in call_arguments->count.
 */
int x1_JS_checkArgs(JSCallArguments *call_arguments, int argument_count, char **argument_names) {
    int index;
    int *argument_types = call_arguments->type;
    JSArgumentValue *argument_values = call_arguments->value;
    char **argument_slots = argument_names;
    int count = argument_count < JS_ARGUMENT_CAPACITY ? argument_count : JS_ARGUMENT_CAPACITY;
    int token_type;
    int peer_index;
    char object_name[JS_NAME_SIZE];
    char *argument;
    char *original_argument;
    JSLookupEntry *entry;
    JSClassRecord *class_record;

    index = 0;
    if (count > 0) {
        do {
            JSPrimitive *primitive_table;
            int *primitive_count;
            original_argument = STR_trim(argument_slots[index]);
            primitive_table = x1_primitive;
            primitive_count = &x1_numPrimitive;
            argument_slots[index] = original_argument;
            argument = original_argument;
            entry = x1_JS_findObject(argument, primitive_table, *primitive_count);
            if (entry != 0) {
                switch (entry->type) {
                case JS_ENTRY_CONSTANT_INTEGER:
                    argument_types[index] = JS_ARGUMENT_INTEGER;
                    argument_values[index].integer = entry->data.integer;
                    break;
                case JS_ENTRY_CONSTANT_FLOAT:
                    argument_types[index] = JS_ARGUMENT_FLOAT;
                    argument_values[index].floating = entry->data.floating;
                    break;
                case JS_ENTRY_INTEGER:
                    argument_types[index] = JS_ARGUMENT_INTEGER;
                    argument_values[index].integer = atoi(argument);
                    break;
                case JS_ENTRY_FLOAT:
                    argument_types[index] = JS_ARGUMENT_FLOAT;
                    argument_values[index].floating = ZGS_DOUBLE_TO_FLOAT(atof(argument));
                    break;
                case JS_ENTRY_STRING:
                    argument_types[index] = JS_ARGUMENT_STRING;
                    argument_values[index].string = STR_trim2(argument, '"');
                    break;
                default:
                    argument_types[index] = 0;
                    argument_values[index].string = argument;
                    break;
                }
            } else {
                /* Not a primitive: try a class name, else keep the raw text. */
                argument = x1_STR_tokenGetNext(argument, x1_jsArgumentDelimiters);
                token_type = x1_STR_tokenGetType();
                /* An argument without a token (an empty one) stays a raw text. */
                entry = argument != 0 ? x1_JS_findObject(argument, x1_primitive, x1_numPrimitive) : 0;
                if (argument == 0) {
                    argument = original_argument;
                }
                if (entry != 0) {
                    if (entry->type == JS_ENTRY_CLASS) {
                        class_record = entry->data.class_record;
                        peer_index = -1;
                        if (token_type == '[') {
                            argument = x1_STR_tokenGetNext(0, x1_jsArgumentDelimiters);
                            token_type = x1_STR_tokenGetType();
                            argument = STR_trim(STR_copyName(object_name, argument != 0 ? argument : ""));
                            entry = x1_JS_findObject(argument, x1_primitive, x1_numPrimitive);
                            if (entry != 0 && token_type == ']') {
                                if (entry->type == JS_ENTRY_INTEGER) {
                                    peer_index = atoi(argument);
                                }
                            } else {
                                argument_types[index] = 0;
                                argument_values[index].integer = 0;
                            }
                        }
                        argument_types[index] = JS_ARGUMENT_OBJECT;
                        argument_values[index].object = JS_getPeer(class_record, peer_index);
                    }
                } else {
                    argument_types[index] = 0;
                    argument_values[index].string = argument;
                }
            }
            index++;
        } while (index < count);
    }
    call_arguments->count = count;
    return 0;
}

/* Runs each statement of source up to limit, calling every class method it names. */
void x1_JS_exec(char *source, char *limit) {
    char line[JS_LINE_SIZE];
    char object_name[JS_NAME_SIZE];
    char *token;
    int token_type;
    JSLookupEntry *entry;

    for (;;) {
        source = STR_getLine(line, sizeof(line), source, limit);
        if (source == 0) {
            break;
        }

        token = x1_STR_tokenGetNext(line, x1_jsTokenDelimiters);
        token_type = x1_STR_tokenGetType();
        while (token != 0) {
            entry = x1_JS_findObject(STR_trim(STR_copyName(object_name, token)), x1_primitive, x1_numPrimitive);
            if (entry != 0 && entry->type == JS_ENTRY_CLASS && entry->data.class_record != 0) {
                x1_JS_callMethod(entry->data.class_record, token_type);
            }

            token = x1_STR_tokenGetNext(0, x1_jsTokenDelimiters);
            token_type = x1_STR_tokenGetType();
        }
    }
}

int x1_STR_tokenGetType(void) {
    return tokenType;
}

/*
 * Returns the next token of text (or of the previous text when text is 0),
 * ending it at one of delimiters. The delimiter that ended it is stored in
 * tokenType. Returns 0 when no token is left.
 */
char *x1_STR_tokenGetNext(char *text, const char *delimiters) {
    char *token_start;
    char *x1_cursor;
    char *end;
    int delimiter_count;
    int delimiter_index;
    unsigned char character;
    int matched_delimiter = 0;

    if (text != 0) {
        tokenCurrent = text;
        tokenLimit = &text[strlen(text)];
    }
    delimiter_count = delimiters != 0 ? strlen(delimiters) : 0;

    x1_cursor = tokenCurrent;
    end = tokenLimit;
    token_start = x1_cursor;
    while (x1_cursor < end) {
        character = (unsigned char)x1_cursor[0];
        /* A quoted string is skipped as part of the token. */
        if (character == '"') {
            x1_cursor++;
            for (;;) {
                character = (unsigned char)x1_cursor[0];
                x1_cursor++;
                if (character == '"' || character == 0) {
                    break;
                }
            }
            continue;
        } else if ((unsigned int)(character - '0') < 10U ||
                   (character == '-' && (unsigned char)((unsigned char)x1_cursor[1] + 208) < 10)) {
            x1_cursor++;
            if (character == '0' && (unsigned char)x1_cursor[0] == 'x') {
                x1_cursor++;
            }

            do {
                character = (unsigned char)*x1_cursor++;
            } while ((unsigned int)(character - 'A') < 6U || (unsigned int)(character - 'a') < 6U ||
                     (unsigned int)(character - '0') < 10U || character == '-' || character == '.');

            x1_cursor--;
        }

        if (character == 0) {
            break;
        }

        matched_delimiter = -1;
        for (delimiter_index = 0; delimiter_index < delimiter_count; delimiter_index++) {
            if (character != (unsigned char)delimiters[delimiter_index]) {
                continue;
            }
            tokenType = character;
            matched_delimiter = delimiter_index;
            x1_cursor[0] = 0;
            break;
        }

        if (matched_delimiter >= 0) {
            break;
        }
        x1_cursor++;
    }

    if (x1_cursor >= end) {
        if (matched_delimiter >= 0) {
            return 0;
        }
        if (token_start == x1_cursor) {
            return 0;
        }
        tokenCurrent = x1_cursor;
        return token_start;
    }
    tokenCurrent = x1_cursor + 1;
    return token_start;
}

/*
 * Copies the next ';'-terminated statement from source into destination,
 * dropping '//' and '#' comments. Returns the position after it, or 0 at
 * the end of the buffer. Nothing is read at or behind limit, and a statement
 * longer than the destination is cut: the original checked neither.
 */
static char *STR_getLine(char *destination, int destination_size, char *source, char *limit) {
    char *destination_end = destination + destination_size - 1;
    int character;

    while (source < limit && (character = *source) < 0x21 && character != 0) {
        source++;
    }

    if (source < limit) {
        character = *source++;
        if (character != ';') {
            do {
                if ((character == '/' && source < limit && *source == '/') || character == '#') {
                    /* A comment runs to the end of its line. */
                    while (source < limit) {
                        character = *source++;
                        if (character == '\n' || character == 0) {
                            break;
                        }
                    }
                } else if (destination < destination_end) {
                    *destination++ = character;
                }

                if (source >= limit) {
                    break;
                }
                character = *source++;
            } while (character != ';');
        }
    }

    source = source < limit ? source : 0;
    *destination = 0;
    return source;
}

/* Copies a name into a JS_NAME_SIZE buffer, cutting what does not fit. */
static char *STR_copyName(char *destination, const char *source) {
    size_t length = strlen(source);

    if (length > JS_NAME_SIZE - 1) {
        length = JS_NAME_SIZE - 1;
    }
    memcpy(destination, source, length);
    destination[length] = 0;
    return destination;
}

/* Removes leading and trailing control characters and spaces in place. */
static char *STR_trim(char *text) {
    int index;

    while (text[0] < 0x21 && text[0] != 0) {
        text++;
    }

    index = strlen(text) - 1;
    if (index >= 0) {
        do {
            if (text[index] < 0x21) {
                text[index] = 0;
            }
            index--;
        } while (index >= 0);
    }
    return text;
}

/* Removes leading and trailing copies of delimiter in place. */
static char *STR_trim2(char *text, int delimiter) {
    int index;

    while (text[0] == delimiter && delimiter != 0) {
        text++;
    }

    index = strlen(text) - 1;
    if (index >= 0) {
        do {
            if (text[index] == delimiter) {
                text[index] = 0;
            }
            index--;
        } while (index >= 0);
    }
    return text;
}
