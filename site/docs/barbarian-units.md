<!-- Barbarian Units: https://jellespijker.github.io/omabook/docs/barbarian-units.html -->

# Barbarian Units

**Barbarian Units** marks the measures in old and imperial units in the book you are reading and shows them in metric in a tooltip: *a hundred feet* shows *about 30 metres*. The book’s text is never changed.

## Install

Install it from *Find plugins* (`I` in the plugin manager), or in a terminal with `omabook plugin add barbarian-units`. It comes from [jellespijker/omabook-barbarian-units](https://github.com/jellespijker/omabook-barbarian-units) (MIT), asks for no permissions, and needs Omabook 0.8.0 or newer.

## What it marks

Length, distance and speed, area, volume, weight and temperature in Fahrenheit, written in figures or in words: inches to leagues, acres, pints and bushels, ounces to tons. A round phrase gets a round answer, told with *about*; a precise figure keeps its precision. Gallons, pints and tons are imperial unless you choose US.

When the words around a phrase don’t settle that it is a measure, nothing is marked, so idioms (*cold feet*), money (*five hundred pounds a year*), names and things (*a stone wall*) are left alone. It reads English; PDFs and comics are not marked.

## While you read

The chapter on the page and the next one are marked as you go. Point at a mark, or tap it, to see the metric measure. `Ctrl`+`Shift`+`U` switches the plugin off or on for the open book, and `Shift`+`U` hides the marks of all plugins. The command *Metric measures: settings* chooses the kinds of measure.

## The AI is optional

Everything above works with no AI. Switched on in its settings, which it is not to start with, a model is asked about unclear phrases only, with the words around each, and on your own computers unless you also allow a hosted one. It never writes a tooltip: the conversion is the plugin’s own code. See [Plugins](plugins.html) for managing plugins.
