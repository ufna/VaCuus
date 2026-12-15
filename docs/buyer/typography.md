# Typography

Use Unicode in logical reading order. Give a mixed-direction label a `dir` value
and a language. Package a font with the glyphs and OpenType tables the text needs.
LatoLatin ships with VaCuus and covers the Latin text in this example.
Replace the Arabic font path with a file under your document root.

```html
<rml>
<head>
<style>
@font-face {
    font-family: "HudArabic";
    src: fonts/HudArabic-Regular.ttf;
    -rmlui-fallback-face: true;
}
body { display: block; font-family: LatoLatin; font-size: 24px; }
div { display: block; }
.title { font-rendering: shaped; }
.zoom { font-rendering: msdf; font-size: 64px; }
</style>
</head>
<body>
<div dir="rtl" lang="ar">تم حفظ الملف 42</div>
<div class="title">Office</div>
<div class="zoom">A7</div>
</body>
</rml>
```

## Choosing a renderer

The inherited RCSS property `font-rendering` accepts three values.

| Value | Intended use | Behaviour |
| --- | --- | --- |
| `auto` (default) | Ordinary HUD text | Arabic, Hebrew, Indic ranges, common combining marks and explicit RTL request shaping. Plain Latin keeps the existing FreeType metrics. |
| `shaped` | OpenType ligatures and scripts outside automatic detection | HarfBuzz shapes every run, including Latin. ICU resolves visual run order. |
| `msdf` | Large labels and text magnified by a transform | The same shaping path draws scalable outlines through a multichannel distance atlas. |

The font engine measures and draws using the same advances and offsets. Set
`font-kerning: none` to disable the OpenType kerning feature. Letter spacing applies
once per shaped cluster. A typeface determines which ligatures exist. Use `lang` to
pass an OpenType language hint and `dir="ltr"`, `dir="rtl"` or `dir="auto"` to
choose the base direction. Set `text-align` separately to place the line.

## Limits and performance

* Direction is resolved per rendered line within a text node. Keep a mixed phrase
  together when its punctuation depends on surrounding text. Separate elements do
  not share a paragraph. Line wrapping, caret movement, selection and editing still
  use RmlUi's logical text model.
* Font fallback follows registered fallback faces in order. Prefer one face covering
  a complete combining sequence. Unknown glyphs use the replacement glyph.
* MSDF generation runs on the UI thread when a glyph is first requested for a
  face and size. It uses 32 texels per em and a four-texel distance range. The
  shader recovers coverage from the median channel and local UV derivatives.
  Use `auto` for small, static labels. Preload frequently magnified labels before
  animation if first-use cost matters.
* Bitmap and colour glyphs, unsupported outlines, font effects and renderers without
  the distance decoder use ordinary FreeType textures. The engine's HarfBuzz and
  ICU libraries enable shaping. A build without those dependencies retains the
  original FreeType path. An SDK without the engine's msdfgen sources retains
  shaped bitmap output for `msdf`.

Run Unreal automation `VaCuus.Font.Typography` to check Arabic fallback, contextual
forms, bidirectional order, the LatoLatin `ffi` ligature and the generated distance
atlas on supported SDKs.
