---
title: CanvasRenderingContext2D
description: "Draws on a canvas, like the standard 2D context, with additions: fragment shaders, rounded corners, CSS shadows and borders, paragraphs"
group: Canvas
---

# CanvasRenderingContext2D

Draws on a canvas, like the standard 2D context, with additions: fragment shaders, rounded corners, CSS shadows and borders, paragraphs.

## Properties

### fillStyle

```ts
fillStyle: string | CanvasGradient | CanvasPattern
```

The fill of shapes and text: a CSS color, a gradient or a pattern.

Colors can be names, `#rgb` or `#rrggbb` (with or without alpha), `rgb()` and `hsl()`. The newer CSS colors (`hwb()`, `oklch()`...) aren't supported.

### font

```ts
font: string
```

The font, written as in CSS (`bold 14px Menlo`). It sets `fontSize`, `fontFamily` (the first family of the list) and `fontStyle`.

### fontFamily

```ts
fontFamily: string
```

The font family: a font loaded with `document.loadFont()`, or a system font. Reading it isn't implemented.

### fontFile

```ts
fontFile: string
```

A font file to use directly. Reading it isn't implemented.

### fontSize

```ts
fontSize: number
```

The font size, in points. Reading it isn't implemented.

### fontSkew

```ts
fontSkew: number
```

The slant of `"italic"` text. Reading it isn't implemented.

### fontStyle

```ts
fontStyle: string
```

`"bold"`, `"italic"`, both, or neither. Reading it isn't implemented.

### fontText

```ts
fontText: string
```

A text that is saved and restored with the state of the context.

The context doesn't read it: its font comes from `fontSize`, `fontFamily` and `fontStyle`. Setting `font` sets all three, and stores its text here.

### globalAlpha

```ts
globalAlpha: number
```

The opacity of everything you draw, from 0 to 1.

### globalCompositeOperation

```ts
globalCompositeOperation: "source-over" | "source-in" | "source-out" | "source-atop" | "destination-over" | "destination-in" | "destination-out" | "destination-atop" | "lighter" | "copy" | "xor" | "multiply" | "screen" | "overlay" | "darken" | "darker" | "lighten" | "color-dodge" | "color-burn" | "hard-light" | "soft-light" | "difference" | "exclusion" | "hue" | "saturation" | "color" | "luminosity"
```

How new drawing is mixed with the existing content. The modes are the ones of the web, and any other value is ignored. `"darker"` is another name for `"darken"`.

### height

```ts
readonly height: number
```

The height of the surface, in pixels.

See also: [`Canvas`](canvas.md), [`Image`](image.md)

### imageSmoothingEnabled

```ts
imageSmoothingEnabled: boolean
```

True if images are smoothed when their size changes.

See also: [`Canvas`](canvas.md)

### lineCap

```ts
lineCap: "butt" | "round" | "square"
```

The shape of the ends of lines.

### lineDashOffset

```ts
lineDashOffset: number
```

The offset at which the dashes start.

### lineJoin

```ts
lineJoin: "miter" | "round" | "bevel"
```

The shape of the corners of lines.

### lineWidth

```ts
lineWidth: number
```

The width of lines.

### miterLimit

```ts
miterLimit: number
```

The limit on how far the corner of two lines can extend when `lineJoin` is `"miter"`.

### shadowBlur

```ts
shadowBlur: number
```

The blur of the shadow.

### shadowColor

```ts
shadowColor: string
```

The color of the shadow.

### shadowOffsetX

```ts
shadowOffsetX: number
```

The horizontal offset of the shadow, to the right.

### shadowOffsetY

```ts
shadowOffsetY: number
```

The vertical offset of the shadow, downward.

### strokeStyle

```ts
strokeStyle: string | CanvasGradient
```

The color or gradient of strokes. Patterns aren't supported.

### textAlign

```ts
textAlign: "left" | "start" | "center" | "right" | "end"
```

How text is aligned horizontally on the `x` it's drawn at.

### textBaseline

```ts
textBaseline: "alphabetic" | "top" | "hanging" | "middle" | "ideographic" | "bottom"
```

Which line of the text sits on the `y` it's drawn at. `"hanging"` and `"ideographic"` are drawn as `"alphabetic"`.

### width

```ts
readonly width: number
```

The width of the surface, in pixels.

See also: [`Canvas`](canvas.md), [`Image`](image.md)

## Methods

### arc()

```ts
arc(x: number, y: number, radius: number, start: number, end: number, ccw?: boolean): void
```

Adds a circular arc to the path. The angles are in radians.

### arcTo()

```ts
arcTo(x1: number, y1: number, x2: number, y2: number, radius: number): void
```

Adds an arc to the path with the given control points and radius, connected to the previous point by a straight line.

### attachFragmentShader()

```ts
attachFragmentShader(glsl: string): CanvasGLProgram
```

Applies a fragment shader to the content of the context, and returns its program. `setShader()` is easier to use. Throws if the shader doesn't compile.

### beginPath()

```ts
beginPath(): void
```

Starts a new path.

### bezierCurveTo()

```ts
bezierCurveTo(cx1: number, cy1: number, cx2: number, cy2: number, x: number, y: number): void
```

Adds a cubic curve to the path.

- `cx1`, `cy1`: First control point
- `cx2`, `cy2`: Second control point
- `x`, `y`: End of the curve

### boxBorders()

```ts
boxBorders(x: number, y: number, width: number, height: number, radius: number, widths: number[], colors: string[]): void
```

Draws the borders of a box. Each side has its own width and color, and the borders follow the rounded corners of the box. Two sides meet along a diagonal, as in CSS.

A side without a color (`null`) or a width isn't drawn. The usual CSS triangle works: a box of size 0 with only one colored border.

- `radius`: Radius of the corners
- `widths`: Widths of the top, right, bottom and left borders
- `colors`: Colors of the borders, in the same order

```js
// A card with a thick blue side
ctx.boxBorders(20, 20, 200, 100, 8, [1, 1, 1, 6], ["#cccccc", "#cccccc", "#cccccc", "#0080ff"]);
```

### boxShadow()

```ts
boxShadow(x: number, y: number, width: number, height: number, radius: number, offsetX: number, offsetY: number, blur: number, spread: number, color: string, inset?: boolean): void
```

Draws the shadow of a box, like `box-shadow` in CSS. The shadow is only drawn around the box, or only inside it with `inset`. Nothing is drawn under the box, so a transparent box stays transparent.

The canvas has to be bigger than the box to show a shadow around it: see the `coating` of the canvas.

- `radius`: Radius of the corners
- `offsetX`: Horizontal offset of the shadow, to the right
- `offsetY`: Vertical offset of the shadow, downward
- `spread`: How much bigger than the box the shadow is (smaller if it's negative)
- `color`: Color of the shadow
- `inset`: True to draw the shadow inside the box. Default: `false`

```js
// A card with a soft shadow under it, and a darker edge inside
ctx.boxShadow(20, 20, 200, 100, 8, 0, 4, 12, 0, "rgba(0, 0, 0, 0.3)");
ctx.fillStyle = "#ffffff";
ctx.fillRect(20, 20, 200, 100, 8, 8);
ctx.boxShadow(20, 20, 200, 100, 8, 0, 0, 0, 1, "rgba(0, 0, 0, 0.2)", true);
```

See also: [`Canvas.coating`](canvas.md#coating)

### breakText()

```ts
breakText(text: string, maxWidth: number): {
  /** The height of the surrounding box */
  height: number
  /** The wrapped text lines */
  lines: string[]
} | null
```

Wraps text over several lines, for a maximum width. A word that doesn't fit goes to the next line. Lines break after a space, a dot, a comma or a dash, and the spaces at a break stay at the end of the line. A word wider than `maxWidth` gets its own line. Joined together, the lines are the original text.

- `maxWidth`: The maximum width of a line
- Returns: null if the text is empty

```js
var canvas = new Canvas(200, 200);
var ctx = canvas.getContext("2d");
document.canvas.add(canvas)

// Draw a background color
ctx.fillStyle = "blue";
ctx.fillRect(0, 0, 200, 200);

// Set the font size (this will impact breakText() computation)
ctx.fontSize = 15;

// Split the text into lines that fit in 200 points
var text = ctx.breakText("Lorem ipsum dolor sit amet, consectetur adipiscing elit.", 200);

var lineOffset = (text.height / text.lines.length) + 5
ctx.fillStyle = "black";

for (var i = 0; i < text.lines.length; i++) {
    ctx.fillText(text.lines[i], 20, lineOffset * i + 20);
}
```

### clearRect()

```ts
clearRect(x: number, y: number, width: number, height: number): void
```

Clears a rectangle.

```js
var canvas = new Canvas(100, 100);
document.canvas.add(canvas);
var ctx = canvas.getContext("2d");
ctx.fillRect(10, 10, 80, 80);
ctx.clearRect(40, 40, 20, 20);
```

See also: [`Canvas`](canvas.md)

### clip()

```ts
clip(): void
```

Clips the next drawings to the inside of the current path.

### closePath()

```ts
closePath(): void
```

Closes the path.

### createImageData()

```ts
createImageData(width: number, height: number): ImageData
```

Creates an empty `ImageData`.

See also: [`Image`](image.md)

### createLinearGradient()

```ts
createLinearGradient(x1: number, y1: number, x2: number, y2: number): CanvasGradient
```

Creates a gradient along a line.

### createPattern()

```ts
createPattern(image: Image, mode: "repeat" | "no-repeat" | "repeat-x" | "repeat-y" | "repeat-mirror"): CanvasPattern
```

Creates a pattern from an image.

- `mode`: How the image repeats. `"repeat-mirror"` flips every other copy

### createRadialGradient()

```ts
createRadialGradient(x1: number, y1: number, r1: number, x2: number, y2: number, r2: number): CanvasGradient
```

Creates a gradient between two circles.

### detachFragmentShader()

```ts
detachFragmentShader(): void
```

Does nothing: a canvas keeps its shader.

### drawImage()

```ts
drawImage(source: Image | Canvas, x: number, y: number): void
drawImage(source: Image | Canvas, x: number, y: number, width: number, height: number): void
drawImage(source: Image | Canvas, sx: number, sy: number, sw: number, sh: number, x: number, y: number, width: number, height: number): void
```

Draws an `Image` or a canvas, whole or in part.

### drawParagraph()

```ts
drawParagraph(paragraph: Paragraph, x: number, y: number): void
```

Draws a paragraph with its current layout. The transforms and the clip of the context apply, but its styles don't.

- `x`: Left of the paragraph
- `y`: Top of the paragraph

See also: [`Paragraph`](paragraph.md), [`Paragraph.layout()`](paragraph.md#layout)

### ellipse()

```ts
ellipse(x: number, y: number, radiusX: number, radiusY: number, rotation: number, startAngle: number, endAngle: number, counterclockwise?: boolean): void
```

Adds an ellipse to the path.

- `radiusX`: Horizontal radius
- `radiusY`: Vertical radius
- `rotation`: Rotation in radians
- `startAngle`: Start angle, in radians
- `endAngle`: End angle, in radians
- `counterclockwise`: True to go counterclockwise. Default: `false`

### fill()

```ts
fill(): void
```

Fills the path.

### fillRect()

```ts
fillRect(x1: number, y1: number, width: number, height: number, rx?: number, ry?: number): void
```

Fills a rectangle. With radii, its corners are rounded.

### fillText()

```ts
fillText(text: string, x: number, y: number, maxWidth?: number): void
```

Draws text in one font, without line breaks. For styled or wrapped text, see `drawParagraph()`.

- `maxWidth`: Ignored: long text isn't squeezed

### getImageData()

```ts
getImageData(left: number, top: number, width: number, height: number): ImageData
```

Returns an `ImageData` with a copy of the pixels in a rectangle of the canvas.

See also: [`Image`](image.md)

### getLineDash()

```ts
getLineDash(): number[]
```

Returns the dashes used for strokes: the list passed to `setLineDash` (repeated twice if it had an odd number of lengths).

- Returns: the lengths of the dashes and gaps

### getPathBounds()

```ts
getPathBounds(): {
  /** Left */
  left: number
  /** Right */
  right: number
  /** Top */
  top: number
  /** Bottom */
  bottom: number
}
```

Returns the bounding rectangle of the path, in surface pixels.

### isPointInPath()

```ts
isPointInPath(x: number, y: number): boolean
```

Checks if a point is in the current path. The position is in surface pixels.

- Returns: true if it is

### iTransform()

```ts
iTransform(scaleX: number, skewY: number, skewX: number, scaleY: number, translateX: number, translateY: number): void
```

Applies the inverse of a transform: it undoes a `transform()` with the same arguments.

### lineTo()

```ts
lineTo(x: number, y: number): void
```

Adds a line to the path, from the last point to this one.

```js
var c = new Canvas(200, 200);
var ctx = c.getContext("2d");

// Create the line
ctx.beginPath();
ctx.moveTo(0,0);
ctx.lineTo(200,200);

// Draw the line
ctx.stroke();
```

### measureText()

```ts
measureText(text: string): {
  /** the width of the bounding box */
  width: number
}
```

Measures the width of a text.

### moveTo()

```ts
moveTo(x: number, y: number): void
```

Moves to a point without drawing a line.

### putImageData()

```ts
putImageData(image: ImageData, x: number, y: number): void
```

Draws the pixels of an `ImageData` on the canvas.

- `x`, `y`: Position of the top left corner, in surface pixels. Transforms don't apply

### quadraticCurveTo()

```ts
quadraticCurveTo(cx: number, cy: number, x: number, y: number): void
```

Adds a quadratic curve to the path: `cx`, `cy` is its control point and `x`, `y` its end.

### rect()

```ts
rect(x: number, y: number, width: number, height: number): void
```

Adds a rectangle to the path.

### resetTransform()

```ts
resetTransform(): void
```

Removes every transform, as `setTransform(1, 0, 0, 1, 0, 0)` does.

### restore()

```ts
restore(): void
```

Restores the last saved state.

### rotate()

```ts
rotate(angle: number): void
```

Rotates everything you draw next.

- `angle`: In radians

### roundRect()

```ts
roundRect(x: number, y: number, width: number, height: number, radius?: number): void
```

Adds a rectangle with rounded corners to the path.

- `radius`: Radius of the corners. Default: `0`

### save()

```ts
save(): void
```

Saves the state of the context: its styles, its transform and its clip. The drawing isn't saved.

### scale()

```ts
scale(x: number, y: number): void
```

Scales everything you draw next.

### setLineDash()

```ts
setLineDash(segments: number[]): void
```

Sets the dashes used for the next strokes.

The list alternates the lengths of dashes and gaps, in the units of the context. An empty list goes back to solid lines, a list with an odd number of lengths is repeated twice, and a list with a negative length changes nothing.

- `segments`: Lengths of the dashes and gaps

```js
var ctx = new Canvas(200, 100).getContext("2d");
ctx.setLineDash([8, 4]);
ctx.beginPath();
ctx.moveTo(10, 50);
ctx.lineTo(190, 50);
ctx.stroke();
```

### setShader()

```ts
setShader(glsl: string): Record<string, number | number[]>
```

Applies a fragment shader to the content of the context, and returns its uniforms as the properties of an object.

The shader is written in WebGL 1 GLSL. nidium declares `uniform sampler2D n_texture` (the content of the context), `varying vec2 n_TexCoord` (the position of the pixel in it) and `uniform vec2 n_Resolution` (the size in pixels). Colors are premultiplied by their alpha.

> Not available in a build that draws with Vulkan.

- `glsl`: The source of the shader. An error is thrown if it doesn't compile
- Returns: an object with a property for each uniform of type `float`, `vec2` to `vec4`, `int` and `ivec2` to `ivec4`. Set the property to set the uniform

```js
var canvas = new Canvas(200, 100);
document.canvas.add(canvas);

var ctx = canvas.getContext("2d");
ctx.fillStyle = "tomato";
ctx.fillRect(0, 0, 200, 100);

var uniforms = ctx.setShader(`
    uniform float amount;
    void main() {
        vec4 c = texture2D(n_texture, n_TexCoord);
        float gray = dot(c.rgb, vec3(0.3, 0.59, 0.11));
        gl_FragColor = vec4(mix(c.rgb, vec3(gray), amount), c.a);
    }`);
uniforms.amount = 0.5;
```

See also: [`BackgroundEffect`](backgroundeffect.md)

### setShaderFile()

```ts
setShaderFile(path: string): Record<string, number | number[]>
```

The same as `setShader()`, with a shader read from a file.

- `path`: The file
- Returns: the uniforms, as with `setShader()`

### setTransform()

```ts
setTransform(scaleX: number, skewY: number, skewX: number, scaleY: number, translateX: number, translateY: number): void
```

Replaces the current transform.

### setVertexOffset()

```ts
setVertexOffset(vertex: number, x: number, y: number): void
```

Moves a vertex of the 4 by 4 grid used to draw the canvas, to deform it.

- `x`, `y`: Distance to move it

### stroke()

```ts
stroke(): void
```

Draws the outline of the path.

### strokeRect()

```ts
strokeRect(x: number, y: number, width: number, height: number, rx?: number, ry?: number): void
```

Draws the outline of a rectangle.

```js
var canvas = new Canvas(100, 100);
document.canvas.add(canvas);
var ctx = canvas.getContext("2d");
ctx.strokeRect(10, 10, 80, 80, 5, 5);
ctx.clearRect(40, 40, 20, 20);
```

See also: [`Canvas`](canvas.md)

### strokeText()

```ts
strokeText(text: string, x: number, y: number, maxWidth?: number): void
```

Draws the outline of text.

- `maxWidth`: Ignored: long text isn't squeezed

### transform()

```ts
transform(scaleX: number, skewY: number, skewX: number, scaleY: number, translateX: number, translateY: number, rotate?: number): void
```

Applies a transform to everything you draw next.

### translate()

```ts
translate(x: number, y: number): void
```

Moves everything you draw next.
