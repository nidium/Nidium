/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_args_h__
#define core_args_h__

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>

namespace Nidium {
namespace Core {

class Args
{
public:
    class ArgsValue
    {
    public:
        ArgsValue() : m_Value(0LL), m_isSet(false)
        {
            m_ValuePtr = NULL;
        }

        void *toPtr() const
        {
            return m_ValuePtr;
        }

        int64_t toInt64() const
        {
            return m_Value;
        }

        int32_t toInt() const
        {
            return static_cast<int32_t>(m_Value);
        }

        bool toBool() const
        {
            return static_cast<bool>(m_Value);
        }

        bool isSet() const
        {
            return m_isSet;
        }

        void set(void *val)
        {
            m_isSet    = true;
            m_ValuePtr = val;
        }

        void set(int64_t val)
        {
            m_isSet = true;
            m_Value = val;
        }

        /* Not an overload of set(): an int would be either */
        void setDouble(double val)
        {
            m_isSet  = true;
            m_Double = val;
        }

        double toDouble() const
        {
            return m_Double;
        }

    private:
        union
        {
            uint64_t m_Value;
            void *m_ValuePtr;
            double m_Double;
        };

        bool m_isSet;
    };

    /*
        The values are part of the object : a message or a task is a single
        allocation.
    */
    static constexpr int kMaxArgs = 10;

    ArgsValue &operator[](int idx)
    {
        if (idx < 0 || idx >= kMaxArgs) {
            ndm_log(NDM_LOG_ERROR, "Args", "Args overflow");
            abort();
        }

        if (idx >= m_FillArgs) {
            m_FillArgs = idx + 1;
        }

        return m_Args[idx];
    }

    /*
        Const version protect against overflow
    */
    const ArgsValue &operator[](int idx) const
    {
        if (idx < 0 || idx >= kMaxArgs) {
            ndm_log(NDM_LOG_ERROR, "Args",
                "/!\\ Overflow in accessing Args value. Begining of the array "
                "returned");
            return m_Args[0];
        }
        return m_Args[idx];
    }

    int size() const
    {
        return m_FillArgs;
    }

private:
    ArgsValue m_Args[kMaxArgs];
    int m_FillArgs = 0;
};

} // namespace Core
} // namespace Nidium

#endif
