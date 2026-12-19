/*
 * Chooses the colour theme of KTextEditor as the user does: on the page Color
 * Themes of the configuration of the editor. KTextEditor does not read its
 * settings file again, so writing the file does not change the theme.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#ifndef THEMEPAGE_H
#define THEMEPAGE_H

#include <QComboBox>
#include <QSignalSpy>
#include <QtTest>
#include <KTextEditor/ConfigPage>
#include <KTextEditor/Editor>
#include <memory>

/**
 * Finds the box in a configuration page that sets the theme. Another box on
 * the same page only selects a theme to edit; it has no empty first item.
 * @param	pPage	A page of the editor configuration
 * @return	The box, or nullptr if this is another page
 */
inline QComboBox* themeBox(const KTextEditor::ConfigPage* pPage)
{
	for (QComboBox* pBox : pPage->findChildren<QComboBox*>()) {
		if (pBox->findData(QStringLiteral("Dracula")) > 0 &&
			pBox->itemData(0).toString().isEmpty()) {
			return pBox;
		}
	}
	return nullptr;
}

/**
 * Creates the page Color Themes of the editor configuration.
 * @return	The page, or nullptr if it was not found
 */
inline std::unique_ptr<KTextEditor::ConfigPage> themePage()
{
	KTextEditor::Editor* pEditor = KTextEditor::Editor::instance();

	for (int i = 0; i < pEditor->configPages(); i++) {
		std::unique_ptr<KTextEditor::ConfigPage> pPage(
			pEditor->configPage(i, nullptr));
		if (themeBox(pPage.get()))
			return pPage;
	}
	return nullptr;
}

/**
 * Chooses a theme, and waits until KTextEditor has reported it.
 * @param	sName	The name of the theme, empty for automatic selection
 * @return	true if successful
 */
inline bool chooseTheme(const QString& sName)
{
	QSignalSpy spy(KTextEditor::Editor::instance(),
		&KTextEditor::Editor::configChanged);
	const std::unique_ptr<KTextEditor::ConfigPage> pPage = themePage();
	if (!pPage)
		return false;

	QComboBox* pBox = themeBox(pPage.get());
	const int nItem = sName.isEmpty() ? 0 : pBox->findData(sName);
	if (nItem < 0)
		return false;

	pBox->setCurrentIndex(nItem);
	pPage->apply();
	return QTest::qWaitFor([&spy]() { return !spy.isEmpty(); });
}

#endif
