/* The model entry the card game's help screen uses, with its real prototype.
 *
 * The shared card header ov10/cgp.h declares nmlModelEntry with an integer parameter (the
 * model was a fixed address). Files that include it cannot also see the declaration of
 * main/nml_model_set.h, so they enter their models through this function. */
#include "main/nml_model_set.h"

/* As src/main/nml_model_set.h declares it. */
void x1_nmlModelEntry(NmlModel *model);

void x1_card_model_entry(void *model) {
    if (model)
        x1_nmlModelEntry((NmlModel *)model);
}
