#pragma once
#include <string>

/** Russian (the source language) or English, chosen in the settings or from the system language. */
bool langEn();
/** Reads the language setting again; call after loading or changing it (main thread). */
void refreshLang();
/** The English text for a Russian one when English is on (thread-safe). */
const char* tr(const char* ru);
/** printf-style formatting of a translated format string. */
std::string trf(const char* ru, ...);
