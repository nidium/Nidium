# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

{
    'includes': ["../src/libapenetwork/gyp/common.gypi"],
    'target_defaults': {
        'default_configuration': 'Release',
        'defines': [
            'NIDIUM_VERSION_STR="<(nidium_version)"',
            'NIDIUM_BUILD="<!@(git rev-parse HEAD)"',
            'NIDIUM_PLATFORM="<(target_os)"',
            '<(nidium_product_define)'
            #'UINT32_MAX=4294967295u',
            #'_FILE_OFFSET_BITS=64',
            #'_HAVE_SSL_SUPPORT'
        ],
        'ldflags': [
            '-L<(nidium_output_third_party_path)',
        ],
        'xcode_settings': {
            "OTHER_LDFLAGS": [
                '-L<(libapenetwork_abs_third_party_path)',
            ],
        },

        'configurations': {
            'Debug': {
                'defines': ['NIDIUM_DEBUG', 'DEBUG', '_DEBUG'],
            },
            'Release': {
                'defines': [ 'NDEBUG'],
            }
        },

        'conditions': [
            ['nidium_enable_breakpad==1', {
                'defines': [ 'NIDIUM_ENABLE_CRASHREPORTER' ],
            }],
            # XXX : Remove me once we switched to .nfs file for privates
            ['nidium_package_embed==1', {
                'defines': [
                    'NIDIUM_EMBED_FILE="<(nidium_embed_bin_header)"',
                    'NIDIUM_PACKAGE_EMBED',
                ]
            }],
            ['profiler==1', {
                'defines': [
                    'NIDIUM_PROFILER',
                ],
                'ldflags': [
                    '-lprofiler'
                ],
                'xcode_settings': {
                    "OTHER_LDFLAGS": [
                        '-fsanitize=address'
                    ],
                }
            }],
        ],

        'target_conditions': [
            ['_type=="static_library"', {
                'standalone_static_library': 1, # disable thin archive
                'xcode_settings': {
                    # gyp would give the linker flags to libtool
                    'OTHER_LDFLAGS=': [],
                },
            }],
        ],
    }
}
