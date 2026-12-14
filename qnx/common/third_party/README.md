# Vendored code

`jsmn.h`: [jsmn](https://github.com/zserge/jsmn) v1.1.0, unmodified, MIT (`LICENSE.jsmn`).

jsmn is a tokeniser, not a validator. Even with `JSMN_STRICT` defined it accepts
some invalid JSON, so `wire_parser.c` must do its own structural and type checks.
