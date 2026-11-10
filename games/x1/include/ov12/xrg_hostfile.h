#ifndef INCLUDE_OV12_XRG_HOSTFILE_H
#define INCLUDE_OV12_XRG_HOSTFILE_H

/* Functions and data used by other translation units. */
int x1_XrgHostCreateOpen(const char *filename);
int x1_XrgHostReadOpen(const char *filename);
int x1_XrgHostSeekTop(int handle);
int x1_XrgHostSeekLast(int handle);
void x1_XrgHostClose(int handle);
int x1_XrgHostRead(int handle, void *buffer, int size);
int x1_XrgHostWrite(int handle, const void *buffer, int size);

#endif /* INCLUDE_OV12_XRG_HOSTFILE_H */
