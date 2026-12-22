#pragma once

// Słowniki tłumaczeń strony, serwowane jako /i18n/<kod>.json. Angielski jest wbudowany w stronę
// (web_page.h), więc tu go nie ma. Nowy język: plik i18n_<kod>.h (szablon: python tools/i18n.py
// template), python tools/gen_web_gz.py, wpis poniżej i wpis w LANGS na początku web_page.h; sprawdzenie: python tools/i18n.py
#include "web_gz.h"  // słowniki spakowane z i18n_<kod>.h (python tools/gen_web_gz.py)

struct I18nLang {
  const char* code;
  const webgz::Asset& json;
};

static const I18nLang I18N_LANGS[] = {
    {"pl", I18N_PL},
};
