/* The host disk (disk_folder.c), set up by the tests. */
#ifndef WE64_DISK_FOLDER_H
#define WE64_DISK_FOLDER_H

/* The folder that stands for the disk (+path+ is kept, not copied). */
void disk_folder_use(const char *path);
/* A write past +bytes+ in one file fails with DISK FULL; 0 for never. */
void disk_folder_full_after(long bytes);

#endif
