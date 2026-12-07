// The colors of YAML in the Arcade's text editors, taken from the theme, so the text reads on the
// light and on the dark background.
import { HighlightStyle, syntaxHighlighting } from "@codemirror/language";
import { tags } from "@lezer/highlight";

const yamlColors = HighlightStyle.define([
  { tag: tags.comment, color: "var(--syn-comment)", fontStyle: "italic" },
  { tag: tags.propertyName, color: "var(--syn-property)" },
  { tag: tags.string, color: "var(--syn-string)" },
  { tag: [tags.bool, tags.null, tags.number, tags.atom], color: "var(--syn-value)" },
  { tag: tags.punctuation, color: "var(--syn-punctuation)" },
  { tag: [tags.keyword, tags.operator], color: "var(--syn-keyword)" },
]);

// The editor extension that paints YAML in the theme's colors.
export const editorColors = syntaxHighlighting(yamlColors);
