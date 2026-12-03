#ifndef INCLUDE_MAIN_MENU_ETHER_H
#define INCLUDE_MAIN_MENU_ETHER_H

int x1_MenuEtherWhoCheck(int etherId);
unsigned char *x1_MenuEtherDataGet(int etherId);
int x1_MenuEtherSetCheck(unsigned short chrNo, unsigned short etherId);

#endif /* INCLUDE_MAIN_MENU_ETHER_H */
