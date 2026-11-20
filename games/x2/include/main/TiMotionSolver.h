#ifndef INCLUDE_MAIN_TIMOTIONSOLVER_H
#define INCLUDE_MAIN_TIMOTIONSOLVER_H

/* Functions of src/main/TiMotionSolver.c that other files call. */

#include "main/TiMRPackage.h"

void x2_tiMotionSolveLocalMatrices(TiMRPackage *pMRPack);
void x2_tiMotionSolveLocalMatricesOld(TiMRPackage *pMRPack);
void x2_tiMotionSolveSkipNodes(TiMRPackage *pMRPack);
void x2_tiMotionSolveSkipNodesOld(TiMRPackage *pMRPack);
void x2_tiMotionUpdateGlobal(TiMRPackage *pMRPack);
void x2_tiMotionUpdateVisibility(TiMRPackage *pMRPack, unsigned char *pVisible);

#endif /* INCLUDE_MAIN_TIMOTIONSOLVER_H */
