#ifndef INCLUDE_OV01_DATA_BOX_H
#define INCLUDE_OV01_DATA_BOX_H

/* Functions of src/ov01/data_box.c that other files call. */

/* Data box access: the quantity of item id in category 1 to 4 (dataBoxPtrGet answers NULL for any other category). */
u16 *x2_dataBoxPtrGet(int category);
int x2_dataBoxChk(int category, int id);
int x2_dataBoxInc(int category, int id);
int x2_dataBoxDec(int category, int id);

/* Per-category wrappers of dataBoxChk, dataBoxInc and dataBoxDec for categories 1 to 4. */
int x2_dataBoxChkCategory1(int id);
int x2_dataBoxIncCategory1(int id);
int x2_dataBoxDecCategory1(int id);
int x2_dataBoxChkCategory2(int id);
int x2_dataBoxIncCategory2(int id);
int x2_dataBoxDecCategory2(int id);
int x2_dataBoxChkCategory3(int id);
int x2_dataBoxIncCategory3(int id);
int x2_dataBoxDecCategory3(int id);
int x2_dataBoxChkCategory4(int id);
int x2_dataBoxIncCategory4(int id);
int x2_dataBoxDecCategory4(int id);
void x2_dataBoxClearAll(void);

#endif /* INCLUDE_OV01_DATA_BOX_H */
