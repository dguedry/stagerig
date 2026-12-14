alphaTab 1.9.0 (https://alphatab.net, https://github.com/CoderLine/alphaTab), as published in the npm package
`@coderline/alphatab`: `dist/alphaTab.min.js`, unchanged.

It draws Guitar Pro charts as pages, in the song's key. StageRig runs it itself: it is JavaScript, so it runs in
QuickJS, a small JavaScript engine compiled in (`external/quickjs`, `Source/TabEngine.cpp`), with
`Resources/tab/driver.js` around it, and its drawing is laid out in pages by `Source/TabPages.cpp`. No browser is
involved. Its music signs are drawn from Bravura (`external/verovio/fonts/Bravura/Bravura.otf`, SIL Open Font
License).

Mozilla Public License 2.0 (`LICENSE`); its source is at the address above. alphaTab asks that the "alphaTab.net"
line it draws on a score stays visible; StageRig leaves it there.
