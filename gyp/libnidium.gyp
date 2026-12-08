# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

{
    'targets': [{
        'target_name': 'libnidium',
        'type': 'static_library',
        'dependencies': [
            '<(nidium_network_path)/gyp/network.gyp:network-includes',
            'libnidiumcore.gyp:libnidiumcore-includes',
        ],
        'include_dirs': [
            '<(nidium_src_path)',
            '<(nidium_interface_path)/',
            '<(nidium_network_path)/',
            '<(nidium_av_path)',
            # Must be before skia, see cmake/skia/config/include/config/SkUserConfig.h
            '../cmake/skia/config',
            '<(third_party_path)/skia/',
            '<(third_party_path)/libzip/lib',
            '<(third_party_path)/rapidxml',
            '<(third_party_path)/ffmpeg/',
            '<(third_party_path)/libcoroutine/source/',
            '<(third_party_path)/basekit/source/',
            '<(third_party_path)/angle/include/',
            '<(third_party_path)/yoga/',
        ],

        'defines': [
            'GL_GLEXT_PROTOTYPES',
        ],

        'direct_dependent_settings': {
            'defines': [ 'GL_GLEXT_PROTOTYPES']
        },

        'conditions': [
            ['target_os=="linux"', {
                'defines': [
                    'EXPORT_JS_API',
                    'IMPL_MFBT',
                    'USE_SYSTEM_MALLOC=1',
                    'ENABLE_ASSEMBLER=1',
                    'ENABLE_JIT=1',
                    'EXPORT_JS_API',
                    'IMPL_MFBT',
                    'UINT32_MAX=4294967295u',
                    '__STDC_CONSTANT_MACROS',
                ],
            }],

            ['target_os=="android"', {
                'defines': [
                    'XML_STATIC',
                ],
            }],
            ['nidium_audio==1', {
                'sources': [
                    '<(nidium_src_path)/Binding/JSAV.cpp',
                    '<(nidium_src_path)/Binding/JSAudio.cpp',
                    '<(nidium_src_path)/Binding/JSAudioContext.cpp',
                    '<(nidium_src_path)/Binding/JSAudioNode.cpp',
                    '<(nidium_src_path)/Binding/JSVideo.cpp',
                ],
                'defines': [ 'NIDIUM_AUDIO_ENABLED' ],
                'includes': [
                    'av.gypi'
                ]
            }],
            ['nidium_webgl==1', {
                'sources': [
                    '<(nidium_src_path)/Binding/JSWebGL.cpp',
                ],
                'defines': [ 'NIDIUM_WEBGL_ENABLED' ],
            }],
            ['nidium_opengles2==1', {
                'direct_dependent_settings': {
                    'defines': [ 'NIDIUM_OPENGLES2']
                },
                'defines': [ 'NIDIUM_OPENGLES2']
            }],
            ['nidium_gl_debug==1', {
                 'defines': [ 'NIDIUM_ENABLE_GL_ERROR' ],
            }],
        ],
        'sources': [
            '<(nidium_src_path)/Frontend/App.cpp',
            '<(nidium_src_path)/Frontend/NML.cpp',
            '<(nidium_src_path)/Frontend/Assets.cpp',
            '<(nidium_src_path)/Frontend/Context.cpp',
            '<(nidium_src_path)/Frontend/InputHandler.cpp',
            '<(nidium_src_path)/Graphics/Gradient.cpp',
            '<(nidium_src_path)/Graphics/Image.cpp',
            '<(nidium_src_path)/Graphics/GLResources.cpp',
            '<(nidium_src_path)/Graphics/GLState.cpp',
            '<(nidium_src_path)/Graphics/CanvasContext.cpp',
            '<(nidium_src_path)/Graphics/CanvasHandler.cpp',
            '<(nidium_src_path)/Graphics/Canvas3DContext.cpp',
            '<(nidium_src_path)/Graphics/GLContext.cpp',
            '<(nidium_src_path)/Graphics/SkiaContext.cpp',
            '<(nidium_src_path)/Graphics/SurfaceCache.cpp',
            '<(nidium_src_path)/Graphics/CanvasSurface.cpp',
            '<(nidium_src_path)/Binding/JSImage.cpp',
            '<(nidium_src_path)/Binding/JSWindow.cpp',
            '<(nidium_src_path)/Binding/JSDocument.cpp',
            '<(nidium_src_path)/Binding/JSCanvas.cpp',
            '<(nidium_src_path)/Binding/JSCanvas2DContext.cpp',
            '<(nidium_src_path)/Binding/JSNML.cpp',
            '<(nidium_src_path)/Binding/JSKeyboard.cpp',
            '<(nidium_src_path)/IO/SystemStream.cpp',
            '<(third_party_path)/yoga/Yoga.c',
            '<(third_party_path)/yoga/YGNodeList.c',
            '<(third_party_path)/yoga/YGNodeList.c',
            '<(third_party_path)/yoga/YGEnums.c',
            '<(third_party_path)/yoga/YGStringEnums.c',
        ],
    }],
}

