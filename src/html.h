/* Turns a web page into short plain text, byte by byte, without keeping it in
   memory. No Amiga dependency. */
#ifndef HTML_H
#define HTML_H

#include "url.h"

/* `emit` receives the text of the page at `address`. A link gives its text, then
   its full address, as models complete a short one wrongly: name <http://...> */
void html_start(void (*emit)(char c), const struct url *address);
void html_byte(unsigned char c);
void html_end(void);

#endif
