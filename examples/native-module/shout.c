/*
    A function of C : what a library of C, or a static one (.a), gives the module
*/
#include <ctype.h>
#include <stddef.h>

/* |text| in capitals, in place (the letters of ASCII : toupper() of C leaves the others) */
void greeter_shout(char *text, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        text[i] = (char)toupper((unsigned char)text[i]);
    }
}
