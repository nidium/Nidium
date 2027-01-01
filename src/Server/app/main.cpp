/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <locale.h>

#include "Server/Server.h"
#include "Core/Utils.h"

using namespace Nidium::Server;

int main(int argc, char **argv)
{
    /*
        The locale of the user, but not for numbers : the C library would then read and
        write them with the decimal separator of the language ("0,5"), where what nidium
        parses and prints is JS ("0.5"). The same as the frontend does (app/linux/main.cpp).
        What the language of the user is doesn't come from here -- Core::System::GetLanguage()
        reads the environment itself, so that it answers the same in both products.
    */
    setlocale(LC_ALL, "");
    setlocale(LC_NUMERIC, "C");

    /* Not a return : the threads of the JS engine are still there */
    Nidium::Core::Utils::Exit(Server::Start(argc, argv));
}
