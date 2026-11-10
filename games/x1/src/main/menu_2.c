#include "common.h"
#include "shared.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/tslider_create.h"
#include "main/twsys_init.h"
#include "x1_script_mem.h"

/*
 * The natives of xeno/util/Menu. Every native receives the calling script thread, the
 * argument slots and the result slot (include/main/jni.h). For an instance method
 * arguments[0] is the menu and the declared parameters follow.
 *
 * A Menu object is the record of a menu of the toolkit itself (TMenu, main/twsys_init.h):
 * Menu.create takes a record from the toolkit and writes the class word into it. The
 * toolkit keeps its records in the game's range, so a slot holds the record's reference.
 *
 * The original followed a null menu and a null string. Here such a call does nothing.
 *
 * The toolkit copies the texts that it is given and reads them up to a NUL. The bytes of a
 * script string carry a count and are not always followed by a NUL, so the natives hand the
 * toolkit copies that are.
 */

/* Maximum number of query strings Menu.addQuery(String[], int) forwards to the menu. */
#define MENU_QUERY_MAX 32

/* Bytes of one text that the toolkit converts (the size of its conversion buffers). */
#define MENU_TEXT_SIZE 0x400

/* The menu record of the Menu object in a slot. */
static TMenu *menuOf(const VMSlot *slot) {
    return x1_JNI_objectFromRef(x1_slotRef(slot), sizeof(TMenu));
}

void x1_Java_xeno_util_Menu_addQuery__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    TMenu *menu = menuOf(&arguments[0]);
    char text[MENU_TEXT_SIZE];

    if (menu != 0 && x1_JNI_getStringUTF(x1_slotRef(&arguments[1]), text, sizeof(text)) >= 0) {
        x1_TMENU_addQuery(menu, text);
    }
}

/* Passes up to MENU_QUERY_MAX query strings from the String[] to the menu. The int is not
 * used. A null element, which the original followed, counts as an empty text. */
void x1_Java_xeno_util_Menu_addQuery__aLjava_lang_String_I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    /* The copies of the texts. The toolkit reads three bytes of a text to recognise the
     * empty one that ends the query, so each copy is followed by three zero bytes. */
    static char copies[MENU_QUERY_MAX * 0x100];
    char *texts[MENU_QUERY_MAX];
    TMenu *menu = menuOf(&arguments[0]);
    VMArrayHeader *array = x1_JNI_objectFromRef(x1_slotRef(&arguments[1]), sizeof(VMArrayHeader));
    const zref *elements;
    char *out = copies;
    int count;
    int index;

    if (menu == 0 || array == 0) {
        return;
    }
    count = array->length;
    if (count > MENU_QUERY_MAX) {
        count = MENU_QUERY_MAX;
    }
    if (count <= 0) {
        return;
    }
    elements = x1_script_ref(array->data, (size_t)count * sizeof(zref));
    if (elements == 0) {
        return;
    }
    for (index = 0; index < count; index++) {
        int room = (int)(copies + sizeof(copies) - out) - 3;
        int length = 0;

        texts[index] = out;
        if (room > 0 && elements[index] != 0) {
            length = x1_JNI_getStringUTF(elements[index], out, room);
            if (length < 0) {
                length = 0;
            }
        }
        if (room > 0) {
            memset(out + length, 0, 3);
            out += length + 3;
        } else {
            /* No room is left: the text is the empty one. */
            texts[index] = copies + sizeof(copies) - 3;
            memset(texts[index], 0, 3);
        }
    }
    x1_TMENU_addQuery2(menu, texts, count);
}

void x1_Java_xeno_util_Menu_addItem__Ljava_lang_String_(JThread *thread, VMSlot *arguments, VMSlot *result) {
    TMenu *menu = menuOf(&arguments[0]);
    char text[MENU_TEXT_SIZE];

    if (menu != 0 && x1_JNI_getStringUTF(x1_slotRef(&arguments[1]), text, sizeof(text)) >= 0) {
        x1_TMENU_addItem(menu, text);
    }
}

/* Menu.create(): takes a menu from the toolkit, makes it an instance of xeno/util/Menu and
 * returns it. Null when the toolkit has no menu left, where the original wrote the class
 * word through null. */
void x1_Java_xeno_util_Menu_create__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    TComponent *menu;

    menu = x1_TMENU_create(-1);
    if (menu == 0) {
        result[0].i = 0;
        return;
    }
    x1_slotSetRef(&result[0], x1_JNI_bindRecord(menu, x1_classJava_xeno_util_Menu));
}

/* Returns the selection result when it is negative (cancelled), otherwise the selected index. */
void x1_Java_xeno_util_Menu_getSelected__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    TMenu *menu = menuOf(&arguments[0]);

    if (menu == 0) {
        result[0].i = 0;
        return;
    }
    if (menu->selectionResult < 0)
        result[0].i = menu->selectionResult;
    else
        result[0].i = menu->selectedItem;
}

/* Stores the two integer location arguments as the menu's x and y floats. */
void x1_Java_xeno_util_Menu_setLocation__II(JThread *thread, VMSlot *arguments, VMSlot *result) {
    TMenu *menu = menuOf(&arguments[0]);

    if (menu == 0) {
        return;
    }
    menu->x = (float)arguments[1].i;
    menu->y = (float)arguments[2].i;
}

/* Empty native. */
void x1_Java_xeno_util_Menu_setVisible__Z(JThread *thread, VMSlot *arguments, VMSlot *result) {}

/* Stores the requested cursor and flags a refresh when it differs from the current selection. */
void x1_Java_xeno_util_Menu_setCursor__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    TMenu *menu = menuOf(&arguments[0]);
    int requested = arguments[1].i;

    if (menu == 0) {
        return;
    }
    if (menu->selectedItem != requested) {
        menu->requestedSelection = requested;
        menu->flags |= TCOMP_FLAG_PRESELECT;
    }
}
