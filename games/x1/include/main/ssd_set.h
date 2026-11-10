#ifndef INCLUDE_MAIN_SSD_SET_H
#define INCLUDE_MAIN_SSD_SET_H

void x1_SsdSetOutputMode(int mode);
void x1_SsdSetSPDIFMode(int mode);
void x1_SsdSetSpuVolume(int unused, int volume);
void x1_SsdSetCDVolume(int unused, int volume);
void x1_SsdSetReverbParameter(int effectSelector, int effectAttr1, int effectAttr2, int effectAttr3);

#endif /* INCLUDE_MAIN_SSD_SET_H */
