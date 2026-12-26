#pragma once
static inline int toupper(int c) { return c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c; }
static inline int isspace(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
