'use strict';

const {
    codes: { ERR_INVALID_ARG_TYPE }, SystemError, validateInt32
} = require('internal/errors');
const { system, priority, platform: g_Platform, arch: g_Arch, constants: { signals, errno } } = native;

const isWindows = g_Platform === 'win32';
const EOL = isWindows ? '\r\n' : '\n';
const names = system('name');

const priorities = {
    PRIORITY_LOW: 19, PRIORITY_BELOW_NORMAL: 10, PRIORITY_NORMAL: 0, PRIORITY_ABOVE_NORMAL: -7, PRIORITY_HIGH: -14,
    PRIORITY_HIGHEST: -20
};

function cidr(address) {
    const bits = address.family === 'IPv4'
        ? address.netmask.split('.').map((part) => (+part).toString(2)).join('')
        : address.netmask.split(':').map((part) => parseInt(part || '0', 16).toString(2)).join('');

    return `${address.address}/${bits.split('1').length - 1}`;
}

function userInfo(options) {
    const user = system('user');

    if (typeof user == 'number') {
        throw new SystemError(user, 'uv_os_get_passwd');
    }
    if (isWindows) {
        user.shell = null;
    }
    if (options?.encoding === 'buffer') {
        const { Buffer } = require('buffer');

        for (const name of ['username', 'homedir', 'shell']) {
            user[name] = user[name] === null ? null : Buffer.from(user[name]);
        }
    }

    return user;
}

module.exports = {
    EOL,
    devNull: isWindows ? '\\\\.\\nul' : '/dev/null',
    constants: Object.freeze({
        UV_UDP_REUSEADDR: 4, signals: Object.freeze({ ...signals }), errno: Object.freeze({ ...errno }),
        priority: Object.freeze(priorities)
    }),
    arch: () => g_Arch,
    availableParallelism: () => system('parallelism'),
    cpus: () => system('cpus'),
    endianness: () => 'LE',
    freemem: () => system('free'),
    getPriority(pid = 0) {
        validateInt32(pid, 'pid');

        const [error, value] = priority(pid);

        if (error < 0) {
            throw new SystemError(error, 'uv_os_getpriority');
        }
        return value;
    },
    homedir: () => system('home'),
    hostname: () => system('hostname'),
    loadavg: () => system('load'),
    machine: () => names[3],
    networkInterfaces() {
        const result = {};

        for (const { name, ...address } of system('addresses')) {
            if (address.family === 'IPv4') {
                delete address.scopeid;
            }

            const { scopeid, ...rest } = address;

            (result[name] ??= []).push({ ...rest, cidr: cidr(address), ...(scopeid === undefined ? {} : { scopeid }) });
        }
        return result;
    },
    platform: () => g_Platform,
    release: () => names[1],
    setPriority(pid, value) {
        if (value === undefined) {
            value = pid;
            pid = 0;
        }
        validateInt32(pid, 'pid');
        validateInt32(value, 'priority', -20, 19);

        const error = priority(pid, value);

        if (error < 0) {
            throw new SystemError(error, 'uv_os_setpriority');
        }
    },
    tmpdir() {
        const { env } = native.global;

        if (isWindows) {
            const path = env.TEMP || env.TMP || `${env.SystemRoot || env.windir}\\temp`;

            return path.length > 1 && path.endsWith('\\') && !path.endsWith(':\\') ? path.slice(0, -1) : path;
        }

        const path = env.TMPDIR || env.TMP || env.TEMP || '/tmp';

        return path.length > 1 && path.endsWith('/') ? path.slice(0, -1) : path;
    },
    totalmem: () => system('total'),
    type: () => names[0],
    uptime: () => system('uptime'),
    userInfo,
    version: () => names[2]
};

for (const name of ['EOL', 'devNull', 'constants']) {
    Object.defineProperty(module.exports, name, { writable: false });
}

/* `${os.hostname}`, as Node */
for (const name of ['arch', 'availableParallelism', 'endianness', 'freemem', 'homedir', 'hostname', 'platform', 'release',
                    'tmpdir', 'totalmem', 'type', 'uptime', 'version', 'machine']) {
    module.exports[name][Symbol.toPrimitive] = () => module.exports[name]();
}
