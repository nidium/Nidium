/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

{
    // The types of OpenGL : WebGLRenderingContext has them, but a build can be without WebGL
    let MapFunc = new Map([
        [0x1406 /* FLOAT */, "uniform1f"],
        [0x8B50 /* FLOAT_VEC2 */, "uniform2fv"],
        [0x8B51 /* FLOAT_VEC3 */, "uniform3fv"],
        [0x8B52 /* FLOAT_VEC4 */, "uniform4fv"],
        [0x1404 /* INT */, "uniform1i"],
        [0x8B53 /* INT_VEC2 */, "uniform2iv"],
        [0x8B54 /* INT_VEC3 */, "uniform3iv"],
        [0x8B55 /* INT_VEC4 */, "uniform4iv"],
    ]);

    CanvasRenderingContext2D.prototype.setShaderFile = function(file) {
        var shader = File.readSync(file, {encoding: "utf8"});

        if (!shader) {
            return;
        }

        return this.setShader(shader);
    }

    CanvasRenderingContext2D.prototype.setShader = function(shader) {

        var program = this.attachFragmentShader(shader);
        var uniforms = program.getActiveUniforms();
        var ret = { __props: {} };

        for (let i of uniforms) {
            let { name, type, location } = i;
            let prop = {
                configurable: true,
                set: function(value) {
                    throw new Error("Unsupported uniform type");
                    return false;
                },
                get: function(prop) {
                    return ret.__props[name] || 0;
                }
            }

            let func = MapFunc.get(type);
            if (func) {
                prop.set = (value) => {
                    program[func](location, value);
                    ret.__props[name] = value;
                }
            }

            Object.defineProperty(ret, name, prop);
        }

        return ret;
    }
}