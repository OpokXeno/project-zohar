#ifndef INCLUDE_MAIN_QUEST_FLAG_SET_H
#define INCLUDE_MAIN_QUEST_FLAG_SET_H

/* Functions of src/main/quest_flag_set.c that other files call. */

void x2_questFlagSet(unsigned int index, int value);
void x2_citizenFlagSet(unsigned int index, int value);
int x2_questFlagGet(unsigned int index);

#endif /* INCLUDE_MAIN_QUEST_FLAG_SET_H */
