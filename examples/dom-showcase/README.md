# DOM showcase

What the standard DOM of nidium does, a page for each subject: rich text, form controls, a reader, animations, elements,
CSS drawing (with its liquid glass), 2D canvases, 3D with three.js on WebGPU, video and sound. No framework and no build:
an NML file, a stylesheet and scripts. The layout follows the window, down to the size of a phone.

```sh
./bin/nidium.app/Contents/MacOS/nidium examples/dom-showcase/index.nml        # macOS
./bin/nidium examples/dom-showcase/index.nml                                  # Linux
```

The 3D page needs three.js: `npm install` in this directory. The others need nothing.

`probe.js` has options to look at it from a script: `--page=motion`, `--size=440x956`, `--shot=shot.png`...

## Credits

`media/big-buck-bunny.mp4` is an excerpt of [Big Buck Bunny](https://peach.blender.org), and `media/song.mp3` one of its
soundtrack: (c) copyright 2008, Blender Foundation / www.bigbuckbunny.org,
[CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). They were cut, made smaller and encoded again.
