#ifndef TINGONE_SETUP_H
#define TINGONE_SETUP_H

#define STORE_FILE "/.local/share/ting/log"
#define BUFF_SIZE 2048
#define MAX_ENTRIES 64

extern char log_buffer[BUFF_SIZE];


// listen for cds attach an Id to the path and start a time.
// TODO: implement cwd observation.
int setup_target_path(const char *target_path, char *rumbu, int is_active);

int extract_data(const char *buffer);

char *read_line();
// after reading the line split the comma seperated values or "|" seperated values
int get_path(const int fd);
int get_duration(const int fd);
int get_frequency(const int fd); //count
int is_active(const int fd);
// after reading the line split the comma seperated values or "|" seperated values

int load_data(const int fd);


int look_up_storage_for_active_path(const int fd, const char *target_path);

// print `export DEV_<PROJECT>='<path>'` for the top dev project (ting env)
int emit_env_exports(char *rumbu);
int emit_list(char *rumbu);
int emit_list_stats(char *rumbu);

#endif /* TINGONE_SETUP_H */
