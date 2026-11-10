#ifndef INCLUDE_OV01_DATA_ETH_NAME_GET_H
#define INCLUDE_OV01_DATA_ETH_NAME_GET_H

/* Name-table accessors of ov01/tu011 (src/ov01/data_eth_name_get.c). Each
 * returns the address of a name-table pointer, so the name is read as
 * `*dataEthNameGet(id)` and the help text as `dataEthNameGet(id)[1]`.
 * dataEthNameGet prints an error and returns 0 for an id <= 0.
 * dataStatNameGet returns 0 for a statType without a table (0 to 6 have one). */
const char **x1_dataEthNameGet(int ethId);
const char **x1_dataStatNameGet(int statType, int index);
const char **x1_dataItmNameGet(int index);
const char **x1_dataSklNameGet(int index);
const char **x1_dataAccNameGet(int index);
const char **x1_dataWepNameGet(int index);
const char **x1_dataBltNameGet(int index);
const char **x1_dataNrmNameGet(int index);
const char **x1_dataSpcNameGet(int index);
/* An enemy's name by character id (33 and up); there is no help text. */
const char **x1_dataEnemyNameGet(int index);
/* A party member's name by character id (1 to 32); there is no help text. */
const char **x1_dataPlayerNameGet(int id);
const char **x1_dataEngNameGet(int index);
const char **x1_dataFrmNameGet(int index);

#endif
