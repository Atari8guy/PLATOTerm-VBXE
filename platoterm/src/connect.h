#ifndef CONNECT_H
#define CONNECT_H

/* connection screen: returns once a server is connected */
void connect_menu(void);

/* save last server + VBXE position to the FujiNet AppKey */
void connect_save_settings(void);

/* name of the connected server */
extern const char *connect_name;

#endif
