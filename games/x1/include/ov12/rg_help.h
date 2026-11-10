#ifndef INCLUDE_OV12_RG_HELP_H
#define INCLUDE_OV12_RG_HELP_H

/* The help screen object; its layout is private to src/ov12/rg_help.c. */
typedef struct RgHelp RgHelp;

/* Functions and data used by other translation units. */
RgHelp *x1_CreateRgHelp(void);
void x1_DisposeRgHelp(RgHelp *pHelp);
int x1_RgHelpIsEnd(RgHelp *pHelp);
void x1_RgHelpPassTime(RgHelp *pHelp, float deltaTime);
void x1_RgHelpDisp(RgHelp *pHelp);

#endif /* INCLUDE_OV12_RG_HELP_H */
