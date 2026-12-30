// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// The texts in the source code are English. Their Chinese versions are all in
// translations/pindesk_zh_CN.ts, which is built into the program.
#pragma once

#include <QString>

namespace pd {

enum class Language { English, Chinese };

// "en" or "zh_CN"; anything else stands for the first language the system is set to.
void setLanguage(const QString &name);

// A text in the language of the program, or in the given one. Always call it with the text itself:
// test_translations looks for the calls and compares them with the translation file.
QString i18n(const char *english);
QString i18n(const char *english, Language language);

}  // namespace pd
