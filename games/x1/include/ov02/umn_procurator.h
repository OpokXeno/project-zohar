#ifndef INCLUDE_OV02_UMN_PROCURATOR_H
#define INCLUDE_OV02_UMN_PROCURATOR_H

#include "main/menu_model.h"
#include "ov02/tsk_umn_object_task_main.h"

/* Functions and data used by other translation units. */
int x1_UmnManzaiControl(void);
int x1_UmnManzaiInit(int event_no);
void x1_tskUmnManzaiWin(UmnObjectTask *task, void *window);
void x1_UmnProcuratorManzai2(MenuModelUnit *task, void *argument);
void x1_UmnProcuratorManzai(MenuModelUnit *task, void *argument);
void x1_UmnProcuratorMail(MenuModelUnit *task, void *argument);
void x1_UmnProcuratorTop(MenuModelUnit *task, void *argument);
void x1_UmnProcuratorGoodBy(MenuModelUnit *task, void *argument);
void x1_UmnProcuratorSet(void);

#endif /* INCLUDE_OV02_UMN_PROCURATOR_H */
