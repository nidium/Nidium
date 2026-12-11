/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Server/Server.h"
#include "Core/Utils.h"

using namespace Nidium::Server;

int main(int argc, char **argv)
{
    /* Not a return : the threads of the JS engine are still there */
    Nidium::Core::Utils::Exit(Server::Start(argc, argv));
}
