---
title: CanvasRenderingContext2D
description: "Draws on a canvas, as the 2D context of the web does, with additions: fragment shaders, round corners, the shadows and the borders of CSS, paragraphs"
group: Canvas
---

# CanvasRenderingContext2D

Draws on a canvas, as the 2D context of the web does, with additions: fragment shaders, round corners, the shadows and the borders of CSS, paragraphs.

## Properties

### fillStyle

```ts
fillStyle: string | CanvasGradient | CanvasPattern
```

What shapes and texts are filled with: a color of CSS, a gradient or a pattern.

### font

```ts
font: string
```

The font, as CSS writes it (`bold 14px Menlo`). Only in an application that has the DOM: elsewhere, use `fontSize`, `fontFamily` and `fontStyle`.

### fontFamily

```ts
fontFamily: string
```

The font: one loaded with `document.loadFont()`, or one of the system.

### fontFile

```ts
fontFile: string
```

A font file to use directly.

### fontSize

```ts
fontSize: number
```

The size of the font, in points.

### fontSkew

```ts
fontSkew: number
```

How much `"italic"` slants the text.

### fontStyle

```ts
fontStyle: string
```

`"bold"`, `"italic"`, both, or neither.

### fontText

```ts
fontText: string
```

Get or set a text that is saved and restored with the state of the context.

The context doesn't read it: its font is what `fontSize`, `fontFamily` and `fontStyle` say. A standard application (an NML file without `dom="none"`) has the `font` property of HTML instead, which sets them from a font of CSS and keeps its text here.

### globalAlpha

```ts
globalAlpha: number
```

The opacity of what is drawn, from 0 to 1.

### globalCompositeOperation

```ts
globalCompositeOperation: "source-over" | "source-in" | "source-out" | "source-atop" | "destination-over" | "destination-in" | "destination-out" | "destination-atop" | "lighter" | "darker" | "copy" | "xor" | "lighten"
```

How what is drawn is mixed with what is there. Reading it isn't implemented.

### height

```ts
height: number
```

The height of the surface, in pixels.

See also: [`Canvas`](canvas.md), [`Image`](image.md)

### imageSmoothingEnabled

```ts
imageSmoothingEnabled: boolean
```

Whether images are smoothed when their size changes.

See also: [`Canvas`](canvas.md)

### lineCap

```ts
lineCap: "butt" | "round" | "square"
```

The ends of the lines.

### lineDashOffset

```ts
lineDashOffset: number
```

Where the dashes start.

### lineJoin

```ts
lineJoin: "miter" | "round" | "bevel"
```

The corners of the lines.

### lineWidth

```ts
lineWidth: number
```

The width of the lines.

### miterLimit

```ts
miterLimit: number
```

How far the corner of two lines can go when `lineJoin` is `"miter"`.

### shadowBlur

```ts
shadowBlur: number
```

How blurred the shadow of what is drawn is.

### shadowColor

```ts
shadowColor: string
```

The color of the shadow of what is drawn.

### shadowOffsetX

```ts
shadowOffsetX: number
```

How far to the right the shadow of what is drawn is.

### shadowOffsetY

```ts
shadowOffsetY: number
```

How far down the shadow of what is drawn is.

### strokeStyle

```ts
strokeStyle: string | CanvasGradient
```

The color or the gradient of what is stroked. Patterns aren't supported.

### textAlign

```ts
textAlign: "left" | "start" | "center" | "right" | "end"
```

Which side of a text is at the position it's drawn at.

### textBaseline

```ts
textBaseline: "alphabetic" | "top" | "hanging" | "middle" | "ideographic" | "bottom"
```

Which line of a text is at the position it's drawn at.

### width

```ts
width: number
```

The width of the surface, in pixels.

See also: [`Canvas`](canvas.md), [`Image`](image.md)

## Methods

### arc()

```ts
arc(x: number, y: number, radius: number, start: number, end: number, ccw?: boolean): void
```

Adds an arc of a circle to the path. The angles are in radians.

### arcTo()

```ts
arcTo(x1: number, y1: number, x2: number, y2: number, radius: number): void
```

Adds an arc to the path with the given control points and radius, connected to the previous point by a straight line.

### attachFragmentShader()

```ts
attachFragmentShader(glsl: string): CanvasGLProgram
```

Puts a fragment shader over what the context drew, and gives its program. `setShader()` is easier to use. Throws when the shader doesn't compile.

### beginPath()

```ts
beginPath(): void
```

Starts a path.

### bezierCurveTo()

```ts
bezierCurveTo(cx1: number, cy1: number, cx2: number, cy2: number, x: number, y: number): void
```

Adds a cubic curve to the path: its two control points, then where it ends.

- `cx1`: CX1position
- `cy1`: CY1position
- `cx2`: CX2position

### boxBorders()

```ts
boxBorders(x: number, y: number, width: number, height: number, radius: number, widths: number[], colors: string[]): void
```

Draws the borders of a box, as CSS does: each side has its width and its color, they follow the round corners of the box, and two sides meet on the line that goes from the corner of the box to the corner of what is inside the borders.

A side without color (`null`) or without width isn't drawn: borders of a box without size, three of them without color, draw a triangle.

- `radius`: Radius of its corners
- `widths`: Widths of the top, right, bottom and left borders
- `colors`: Their colors

```js
// A card with a thick blue side
ctx.boxBorders(20, 20, 200, 100, 8, [1, 1, 1, 6], ["#cccccc", "#cccccc", "#cccccc", "#0080ff"]);
```

### boxShadow()

```ts
boxShadow(x: number, y: number, width: number, height: number, radius: number, offsetX: number, offsetY: number, blur: number, spread: number, color: string, inset?: boolean): void
```

Draws the shadow of a box, as `box-shadow` of CSS: only around the box (nothing is drawn under it, so a box that is transparent stays so), or only inside it with `inset`.

The canvas has to be bigger than the box to show a shadow around it: see the `coating` of the canvas.

- `radius`: Radius of its corners
- `offsetX`: How far to the right the shadow is
- `offsetY`: How far down the shadow is
- `spread`: How much bigger than the box the shadow is (smaller, when negative)
- `color`: Color of the shadow
- `inset`: The shadow is inside the box. Default: `false`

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
}
```

Wrap text over multiple lines based on a maximum width. A word that doesn't fit goes to the next line, which starts after a space, a dot, a comma or a dash; the spaces where a line breaks stay at the end of that line. A word wider than `maxWidth` has a line of its own. Joined, the lines are the text.

- `maxWidth`: The maximal width where the text should fit in

```js
var canvas = new Canvas(200, 200);
var ctx = canvas.getContext("2d");
document.canvas.add(canvas)

// Draw a background color
ctx.fillStyle = "blue";
ctx.fillRect(0, 0, 200, 200);

// Set the font size (this will impact breakText() computation)
ctx.fontSize = 15;

// Call breaktTxt to calculate how the text should spawn on multiple lines given a maximum width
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

Clear a rectangle.

```js
var canvas = new Canvas(100, 100);
    document.canvas.add(canvas);
    var ctx = canvas.getContext('2d');
    ctx.rect(10, 10, 80, 80);
    ctx.clearRect( 40, 40, 20, 20 );
```

See also: [`Canvas`](canvas.md)

### clip()

```ts
clip(): void
```

Clip a region of any shape or size.

### closePath()

```ts
closePath(): void
```

Close the path.

### createImageData()

```ts
createImageData(x: number, y: number): ImageData
```

Makes an empty `ImageData`.

See also: [`Image`](image.md)

### createLinearGradient()

```ts
createLinearGradient(x1: number, y1: number, x2: number, y2: number): CanvasGradient
```

Makes a gradient along a line.

### createPattern()

```ts
createPattern(image: Image, mode?: string): CanvasPattern
```

Makes a pattern of an image.

- `mode`: Pattern mode. Default: `repeat`

### createRadialGradient()

```ts
createRadialGradient(x1: number, y1: number, r1: number, x2: number, y2: number, r2: number): CanvasGradient
```

Makes a gradient between two circles.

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

Draws a paragraph, as it was laid out. The transformations and the clip of the context apply, not its styles.

- `x`: Left of the paragraph
- `y`: Top of the paragraph

See also: [`Paragraph`](paragraph.md), [`Paragraph.layout()`](paragraph.md#layout)

### ellipse()

```ts
ellipse(x: number, y: number, radiusX: number, radiusY: number, rotation: number, startAngle: number, endAngle: number, counterclockwise?: boolean): void
```

Adds an ellipse to the path. Only in an application that has the DOM.

- `radiusX`: Horizontal radius
- `radiusY`: Vertical radius
- `rotation`: Rotation in radians
- `startAngle`: Where it starts, in radians
- `endAngle`: Where it ends, in radians
- `counterclockwise`: The way it turns. Default: `false`

### fill()

```ts
fill(): void
```

Fill a path.

### fillRect()

```ts
fillRect(x1: number, y1: number, width: number, height: number, rx?: number, ry?: number): void
```

Fills a rectangle. With radii, its corners are round.

### fillText()

```ts
fillText(text: string, x: number, y: number, maxWidth: number): void
```

Draws a text in one font, without line breaks. For real text, see `drawParagraph()`.

- `maxWidth`: Maximum width where the text must fit in.

### getImageData()

```ts
getImageData(left: number, top: number, width: number, height: number): ImageData
```

Returns an `ImageData` object that copies the pixel data for the specified rectangle on a canvas.

See also: [`Image`](image.md)

### getLineDash()

```ts
getLineDash(): number[]
```

Get the dashes of what is stroked: the list given to `setLineDash` (twice, if it had an odd number of lengths).

- Returns: lengths of the dashes and of the gaps

### getPathBounds()

```ts
getPathBounds(): {
  /** left size */
  left: number
  /** right size */
  right: number
  /** top size */
  top: number
  /** bottom size */
  bottom: number
}
```

The rectangle the path is in, in pixels of the surface.

### isPointInPath()

```ts
isPointInPath(x: number, y: number): boolean
```

Whether a point is in the current path, in pixels of the surface.

- Returns: true when it is

### iTransform()

```ts
iTransform(scaleX: number, skewX: number, skewY: number, scaleY: number, translateX: number, translateY: number): void
```

Transform a drawing.

### lineTo()

```ts
lineTo(x: number, y: number): void
```

Adds a new point to a line.

 The line created is from the last specified point to that point.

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

Determine the size of text.

### moveTo()

```ts
moveTo(x: number, y: number): void
```

Goes to a point without drawing a line.

### putImageData()

```ts
putImageData(image: ImageData, width: number, height: number): void
```

Puts the image data (from a specified `ImageData` object) back onto the canvas.

### quadraticCurveTo()

```ts
quadraticCurveTo(cx: number, cy: number, x: number, y: number): void
```

Adds a quadratic curve to the path: its control point, then where it ends.

### rect()

```ts
rect(x: number, y: number, width: number, height: number): void
```

Adds a rectangle to the path.

### resetTransform()

```ts
resetTransform(): void
```

Goes back to no transform. Only in an application that has the DOM: elsewhere, use `setTransform(1, 0, 0, 1, 0, 0)`.

### restore()

```ts
restore(): void
```

Restore a drawing.

### rotate()

```ts
rotate(angle: number): void
```

Rotate the current drawing.

### roundRect()

```ts
roundRect(x: number, y: number, width: number, height: number, radius?: number): void
```

Adds a rectangle with round corners to the path.

- `radius`: Radius of the corners. Default: `0`

### save()

```ts
save(): void
```

Save a drawing.

### scale()

```ts
scale(x: number, y: number): void
```

Scale the current drawing.

### setLineDash()

```ts
setLineDash(segments: number[]): void
```

Set the dashes of what is stroked from now on.

The list has the lengths of the dashes and of the gaps, in turn, in the units of the context. An empty list gives plain lines again, a list with an odd number of lengths is used twice, and one with a negative length changes nothing.

- `segments`: Lengths of the dashes and of the gaps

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

Puts a fragment shader over what the context drew, and gives its uniforms as the properties of an object.

The shader is written in the GLSL of WebGL 1. nidium declares `uniform sampler2D n_texture` (what was drawn), `varying vec2 n_TexCoord` (the place of the pixel in it) and `uniform vec2 n_Resolution` (the size in pixels). Colors are premultiplied by their alpha.

> Not available in a build that draws with Vulkan.

- `glsl`: The source of the shader. An error is thrown when it doesn't compile
- Returns: an object with a property for each uniform of type `float`, `vec2` to `vec4`, `int` and `ivec2` to `ivec4`: setting it sets the uniform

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
- Returns: the uniforms, as `setShader()` gives them

### setTransform()

```ts
setTransform(scaleX: number, skewX: number, skewY: number, scaleY: number, translateX: number, translateY: number): void
```

Replaces the transform.

### setVertexOffset()

```ts
setVertexOffset(vertex: number, x: number, y: number): void
```

Moves a vertex of the 4 by 4 grid the canvas is drawn with, to deform it.

- `x`: X y2yPosition

### stroke()

```ts
stroke(): void
```

Actually draw a path.

### strokeRect()

```ts
strokeRect(x: number, y: number, width: number, height: number, rx: number, ry: number): void
```

Draws the outline of a rectangle.

```js
var canvas = new Canvas(100, 100);
    document.canvas.add(canvas);
    var ctx = canvas.getContext('2d');
    ctx.strokeRect(10, 10, 80, 80, 5, 5);
    ctx.clearRect( 40, 40, 20, 20 );
```

See also: [`Canvas`](canvas.md)

### strokeText()

```ts
strokeText(text: string, x: number, y: number, maxWidth: number): void
```

Draws the outline of a text.

- `maxWidth`: Maximum width where the text must fit in.

### transform()

```ts
transform(scaleX: number, skewX: number, skewY: number, scaleY: number, translateX: number, translateY: number, rotate?: number): void
```

Transform the current drawing.

### translate()

```ts
translate(x: number, y: number): void
```

Translate the current drawing.
