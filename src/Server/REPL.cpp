/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Server/REPL.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <pwd.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <pthread.h>
#include <semaphore.h>
#include <sys/types.h>

#include <linenoise.h>

#include "Binding/NidiumJS.h"


using Nidium::Core::SharedMessages;

namespace Nidium {
namespace Server {

enum ReplMessage
{
    kReplMessage_Readline
};

static void *nidium_repl_thread(void *arg)
{
    REPL *repl = static_cast<REPL *>(arg);
    char *line;
    const char *homedir;
    char historyPath[PATH_MAX];

    if ((homedir = getenv("HOME")) == NULL) {
        homedir = getpwuid(getuid())->pw_dir;
    }

    sprintf(historyPath, "%s/%s", homedir, ".nidium-repl-history");

    linenoiseInit();
    linenoiseHistoryLoad(historyPath);

repl:
    while ((line = linenoise(repl->isContinuing() ? "... " : "nidium> "))
           != NULL) {
        repl->setExitCount(0);

        linenoiseHistoryAdd(line);
        linenoiseHistorySave(historyPath);

        if (!repl->postMessage(line, kReplMessage_Readline)) {
            /* Nobody reads the messages anymore, nor will answer */
            free(line);
            return NULL;
        }

        sem_wait(repl->getReadLineLock());
    }

    int exitcount = repl->getExitCount();

    repl->setExitCount(exitcount + 1);

    if (exitcount == 0) {
        printf("(To exit, press ^C again)\n");
        goto repl;
    }

    kill(getppid(), SIGINT);

    return NULL;
}

// {{{ REPL
REPL::REPL(Nidium::Binding::NidiumJS *js)
    : m_JS(js), m_Continue(false), m_ExitCount(0)
{
    m_Buffer = buffer_new(512);

    sem_init(&m_ReadLineLock, 0, 0);

    pthread_create(&m_ThreadHandle, NULL, nidium_repl_thread, this);
}


void REPL::onMessage(const SharedMessages::Message &msg)
{
    buffer_append_string(m_Buffer, static_cast<char *>(msg.dataPtr()));

    JS::RootedObject rgbl(m_JS->m_Cx, JS::CurrentGlobalOrNull(m_JS->m_Cx));

    if (JS_Utf8BufferIsCompilableUnit(m_JS->m_Cx, rgbl,
                                      (char *)m_Buffer->data, m_Buffer->used)) {

        m_Continue = false;

        char *ret = m_JS->LoadScriptContentAndGetResult(
            reinterpret_cast<char *>(m_Buffer->data), m_Buffer->used,
            "commandline");

        if (ret) {
            printf("%s\n", ret);
            free(ret);
        }

        m_Buffer->used = 0;
    } else {
        m_Continue = true;
    }

    free(msg.dataPtr());

    sem_post(&m_ReadLineLock);
}

void REPL::onMessageLost(const SharedMessages::Message &msg)
{
    free(msg.dataPtr());
}

REPL::~REPL()
{
    /*
        TODO : stop thread and pthread_join()
    */
    /* Calls onMessageLost(), which ~Messages() can't do anymore */
    this->cleanupMessages();
    buffer_destroy(m_Buffer);
}
// }}}

} // namespace Server
} // namespace Nidium
