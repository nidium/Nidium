# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

{
    'targets': [{
        'target_name': '<(nidium_exec_name)',
        'type': 'executable',
        'dependencies': [
            'libnidium.gyp:*',
            'libnidiumcore.gyp:*',
            '<(nidium_network_path)/gyp/network.gyp:*',
        ],
        'includes': [
            'interface.gypi',
        ],
        'include_dirs': [
            '<(third_party_path)/SDL3/include/',
        ],
        'conditions': [
            ['nidium_enable_breakpad==1', {
                'dependencies': [
                    'crashreporter.gyp:nidium-crash-reporter',
                    'third-party/breakpad.gyp:*'
                 ],
                'defines': [
                    'NIDIUM_CRASH_COLLECTOR_HOST="<(nidium_crash_collector_host)"',
                    'NIDIUM_CRASH_COLLECTOR_PORT=<(nidium_crash_collector_port)',
                    'NIDIUM_CRASH_COLLECTOR_ENDPOINT="<(nidium_crash_collector_endpoint)"',
                ],
            }],
            ['target_os=="linux"', {
                'product_dir': '<(nidium_exec_path)',
                'conditions': [
                    ['nidium_enable_breakpad==1', {
                        'dependencies': [
                            'crashreporter.gyp:nidium-crash-reporter',
                         ],
                    }],
                ],
                'ldflags': [
                    '-rdynamic',
                ],
                'link_settings': {
                    'libraries': [
                        '-lskia',
                        '-lyogacore',
                        '-ltranslator',
                        '-lpreprocessor',
                        '-langle_common',
                        '-lSDL3',
                        '-lGL',
                        '-lfreetype',
                        '-lrt',
                        '-ldl',
                        '-lzip',
                    ],
                },
                'include_dirs': [
                    '<(nidium_interface_path)/linux/',
                ],
                'sources': [
                    '<(nidium_app_path)/linux/main.cpp',
                ],
                #'actions': [{
                #    'action_name': 'strip',
                #    'inputs': '$(PRODUCT_DIR)/<(nidium_exec_name)',
                #    'outputs': '$(PRODUCT_DIR)/<(nidium_exec_name)',
                #    'action': ['strip', '$(PRODUCT_DIR)/<(nidium_exec_name)']
                #}]
            }],
            ['target_os=="mac"', {
                # XXX : Dono why, but this has no effect
                "xcode_settings": {
                    'STRIP_INSTALLED_PRODUCT': 'YES',
                    'COPY_PHASE_STRIP': 'YES',
                    'DEBUGGING_SYMBOLS': 'NO',
                    'DEAD_CODE_STRIPPING': 'YES',
                    "OTHER_LDFLAGS": [
                        '-rdynamic',
                    ]
                },
                'conditions': [
                    ['nidium_enable_breakpad==1', {
                        'include_dirs': [
                            '<(third_party_path)/breakpad/src/client/mac/Framework/',
                            '<(third_party_path)/breakpad/src/client/apple/Framework/'
                        ],
                        "xcode_settings": {
                            'DEBUG_INFORMATION_FORMAT': 'dwarf-with-dsym',
                            'DEPLOYEMENT_POSTPROCESSING': 'YES',
                        }
                    }],
                ],
                "link_settings": {
                    'libraries': [
                        '$(SDKROOT)/System/Library/Frameworks/Carbon.framework',
                        '$(SDKROOT)/System/Library/Frameworks/ForceFeedback.framework',
                        # Needed by SDL3
                        '$(SDKROOT)/System/Library/Frameworks/UniformTypeIdentifiers.framework',
                        '$(SDKROOT)/System/Library/Frameworks/Metal.framework',
                        '$(SDKROOT)/System/Library/Frameworks/QuartzCore.framework',
                        '$(SDKROOT)/System/Library/Frameworks/IOKit.framework',
                        '$(SDKROOT)/System/Library/Frameworks/Cocoa.framework',
                        '$(SDKROOT)/System/Library/Frameworks/OpenGL.framework',
                        # On OSX if libjs_static.a is linked after libskia.a there is
                        # an issue with duplicate symbols (seems like gyp does not respect
                        # the link order)
                        'libjs_static.a',
                        'libskia.a',
                        'libyogacore.a',
                        'libtranslator.a',
                        'libpreprocessor.a',
                        'libangle_common.a',
                        'libSDL3.a',
                        'libzip.a',
                        'libbz2.dylib',
                        'libiconv.dylib'
                    ],

                },
                'include_dirs': [
                    '<(nidium_interface_path)/osx/',
                ],
                'sources': [
                    '<(nidium_app_path)/osx/main.mm',
                    '<(nidium_app_path)/osx/AppDelegate.mm',
                ],
                'postbuilds': [
                    {
                        'postbuild_name': 'Create nidium.app',
                        'action': [
                            '<(nidium_tools_path)/osx_bundle.sh',
                            '${BUILT_PRODUCTS_DIR}/<(nidium_exec_name)',
                            '<(nidium_resources_path)',
                            '<(mac_deployment_target)',
                            '<(nidium_exec_path)/<(nidium_exec_name).app',
                        ]
                    },
                ]
            }],
        ],
    }]
}
