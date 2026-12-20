/***************************************************************************
 *
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 ***************************************************************************/

#include <algorithm>
#include <iterator>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include "frontends/classquery.h"

Q_LOGGING_CATEGORY(lcClassQuery, "kscope.frontend.classquery", QtInfoMsg)

namespace {

/** Separates the parts of a name in a key (see ClassQuery::nameKey()). */
const QLatin1String SEP("::");

/** The start of the names that Ctags gives to unnamed types. */
const char ANON[] = "__anon";

/**
 * @param	baKind	The full name of a kind
 * @return	true for the kinds of types that have members
 */
bool isOwnerKind(QByteArrayView baKind)
{
	static const char* const KINDS[] = { "class", "struct", "union", "interface",
		"enum", "trait", "implementation", "module", "object", "protocol",
		"category", "record" };

	return std::any_of(std::begin(KINDS), std::end(KINDS),
		[baKind](const char* szKind) { return baKind == QByteArrayView(szKind); });
}

/**
 * @param	baKind	The full name of a kind
 * @return	true for the kinds that define a type. An implementation, as in Rust,
 *			adds members to a type that is defined elsewhere
 */
bool isDefinitionKind(QByteArrayView baKind)
{
	return isOwnerKind(baKind) && baKind != "implementation";
}

/**
 * Gives the separator that Ctags writes between the parts of a name, for data
 * without a scope that shows it.
 * @param	baLanguage	The language
 * @return	The separator
 */
QLatin1String defaultSeparator(QByteArrayView baLanguage)
{
	for (const char* szLanguage : { "C", "C++", "CUDA", "Rust", "QtMoc" }) {
		if (baLanguage == QByteArrayView(szLanguage))
			return SEP;
	}

	return QLatin1String(baLanguage == "PHP" ? "\\" : ".");
}

/**
 * Puts a name behind a scope.
 * @param	sScope	The key of the scope, empty for none
 * @param	sKey	The key of the name
 * @return	The key of the full name
 */
QString joinKeys(const QString& sScope, const QString& sKey)
{
	return sScope + sKey;
}

/**
 * @param	sKey	A key
 * @return	The key without its last part, empty if it has only one
 */
QString parentKey(const QString& sKey)
{
	return sKey.left(std::max<qsizetype>(sKey.lastIndexOf(SEP), 0));
}

/**
 * @param	sKey	A key
 * @return	Its last part
 */
QString lastKeyPart(const QString& sKey)
{
	const qsizetype nPos = sKey.lastIndexOf(SEP);

	return nPos < 0 ? sKey : sKey.mid(nPos + SEP.size());
}

/**
 * Gives the key for looking up the prototypes of a method. Many classes can have a
 * method of the same name, such as "run".
 * @param	sMember		The name of the method
 * @param	sScopeKey	The key of its class, which may lack the first parts
 * @return	The name and the last part of the class
 */
QString prototypeId(const QString& sMember, const QString& sScopeKey)
{
	return sMember + QLatin1Char('\n') + lastKeyPart(sScopeKey);
}

/**
 * Finds the type in the typeref field of a tag.
 * @param	baTyperef	The field, such as "struct:name *", or "typename:name" if
 *						the source has the name only
 * @return	The name of the type, empty if it is no class, structure, union or
 *			enumeration. After "typename", it can be any type, also "int"
 */
QString referredType(QByteArrayView baTyperef)
{
	const qsizetype nColon = baTyperef.indexOf(':');

	if (nColon < 0 || (!isDefinitionKind(baTyperef.first(nColon)) &&
		baTyperef.first(nColon) != "typename")) {
		return QString();
	}

	QString sName = ClassTag::unescape(baTyperef.sliced(nColon + 1));
	for (const char* szWord : { "const ", "volatile " }) {
		if (sName.startsWith(QLatin1String(szWord)))
			sName.remove(0, qstrlen(szWord));
	}

	// The rest is "*", "[]" and the like
	for (qsizetype i = 0; i < sName.size(); i++) {
		if (QStringLiteral(" *[(&").contains(sName.at(i)))
			return sName.left(i);
	}

	return sName;
}

/**
 * The text of a query about classes.
 */
class NamePattern
{
public:
	/**
	 * @param	sText	The text; a leading "::" asks for exactly this full name
	 * @param	bCase	true if the case matters
	 */
	NamePattern(const QString& sText, bool bCase) :
		m_sKey(ClassQuery::nameKey(sText)),
		m_bExact(sText.trimmed().startsWith(SEP)),
		m_case(bCase ? Qt::CaseSensitive : Qt::CaseInsensitive)
	{
	}

	/**
	 * @param	sKey	The key of a full name
	 * @return	true if the name fits: its last parts are those of the text
	 */
	bool matches(const QString& sKey) const
	{
		if (m_sKey.isEmpty())
			return false;

		return m_bExact ? sKey.compare(m_sKey, m_case) == 0 :
			sKey.endsWith(m_sKey, m_case);
	}

private:
	QString m_sKey;
	bool m_bExact;
	Qt::CaseSensitivity m_case;
};

/**
 * Reads the class data for one query.
 * The first pass collects the types of the project; the queries for members read
 * the file again, as a type may follow its members. The file stays open, so both
 * passes see the same data even if a build replaces the file.
 */
class ClassScan
{
public:
	ClassScan(const QString& sPath, const std::atomic<bool>& bCancel) :
		m_file(sPath), m_sDir(QFileInfo(sPath).absolutePath()), m_bCancel(bCancel)
	{
	}

	bool open();
	void readTypes();
	void findMembers(const NamePattern& pattern);
	void findOwner(const QString& sText, bool bCase);
	void findParents(const NamePattern& pattern);
	void findChildren(const NamePattern& pattern);

	/** The results. */
	QList<ClassRecord> m_listRecords;

	/** Lines that are no tags. */
	int m_nDamaged = 0;

	/** Lines read in the last pass. */
	int m_nLines = 0;

	/** true if the file could not be read to its end. */
	bool m_bFailed = false;

	/** @return	The number of types found */
	qsizetype types() const { return m_listTypes.size(); }

private:
	/** A type that is defined in the project. */
	struct TypeDef
	{
		/** The key of the full name. */
		QString sKey;

		/** The line of the file that describes it. */
		QByteArray baLine;

		/** true if the type has parents. */
		bool bParents;
	};

	/** A member that may be the definition of a method declared in a class. */
	struct Member
	{
		ClassRecord rec;

		/** The name of the member. */
		QString sMember;

		/** The key of the class in the scope of the tag. */
		QString sScopeKey;

		/** true for a function without an access. */
		bool bDefinition;
	};

	QFile m_file;
	QString m_sDir;
	const std::atomic<bool>& m_bCancel;

	/** The types, in the order of the file. */
	QList<TypeDef> m_listTypes;

	/** The indexes of the types with a key. */
	QMultiHash<QString, qsizetype> m_hashByKey;

	/** The indexes of the types with a last part. */
	QMultiHash<QString, qsizetype> m_hashByLast;

	/** The types that typedefs stand for: key of the typedef, key of the type. */
	QMultiHash<QString, QString> m_hashTypedefs;

	/** The typedefs of unnamed types: key of the type, name of the typedef. */
	QHash<QString, QString> m_hashAnonNames;

	/** The unnamed types in a class. */
	QSet<QString> m_setAnonInner;

	/** The unnamed types that a variable or typedef is declared with. */
	QSet<QString> m_setAnonUsed;

	/** The separator of each language, as found in its scopes. */
	QHash<QByteArray, QString> m_hashSeparators;

	/** The records found, to leave out equal ones. */
	QSet<QString> m_setSeen;

	/** The prototypes: prototypeId(), key of the class. */
	QMultiHash<QString, QString> m_hashPrototypes;

	/** Possible results of the queries for members. */
	QList<Member> m_listMembers;

	template<class Function>
	void eachTag(Function fn);
	QString displayName(const ClassTag& tag) const;
	QString absolutePath(QByteArrayView baFile) const;
	ClassRecord typeRecord(const TypeDef& type) const;
	void add(const ClassRecord& rec);
	QString innerOwner(const QString& sKey) const;
	QString ownerName(const QString& sScope) const;
	QSet<QString> typedefTargets(const NamePattern& pattern) const;
	QStringList parentsOf(const ClassTag& tag) const;
	QList<qsizetype> typesOf(const QString& sKey, const QString& sExcept) const;
	QList<qsizetype> resolve(const QString& sParent, const QString& sChild) const;
	void collectMember(const ClassTag& tag, const QString& sScopeKey,
		const QString& sName);
	void addMembers();
	bool isDeclared(const Member& member) const;
};

/**
 * Opens the file.
 * @return	true if successful, false otherwise
 */
bool ClassScan::open()
{
	if (m_file.open(QIODevice::ReadOnly))
		return true;

	qCWarning(lcClassQuery) << "cannot read" << m_file.fileName()
		<< m_file.errorString();
	return false;
}

/**
 * Reads the file from its start, and calls a function for each tag.
 * @param	fn	Called with a ClassTag and its line
 */
template<class Function>
void ClassScan::eachTag(Function fn)
{
	m_file.seek(0);
	m_nLines = 0;
	m_nDamaged = 0;

	while (!m_bCancel) {
		QByteArray baLine = m_file.readLine();
		ClassTag tag;

		// Even a blank line has its line break. QFile::atEnd() stays false after
		// an error
		if (baLine.isEmpty()) {
			if (m_file.error() != QFileDevice::NoError) {
				qCWarning(lcClassQuery) << "cannot read" << m_file.fileName()
					<< m_file.errorString();
				m_bFailed = true;
			}
			break;
		}

		if (baLine.endsWith('\n'))
			baLine.chop(1);
		m_nLines++;

		// Information about the file itself
		if (baLine.isEmpty() || baLine.startsWith("!_"))
			continue;

		if (!tag.parse(baLine)) {
			m_nDamaged++;
			continue;
		}

		fn(tag, baLine);
	}
}

/**
 * Collects the types and typedefs of the project.
 */
void ClassScan::readTypes()
{
	struct Typedef
	{
		QString sKey, sName, sTarget;
	};
	QList<Typedef> listTypedefs;

	eachTag([&](const ClassTag& tag, const QByteArray& baLine) {
		// The scopes show how a language writes full names
		if (!tag.baScope.isEmpty() && !m_hashSeparators.contains(
			tag.baLanguage.toByteArray())) {
			for (const char* szSep : { "::", ".", "\\" }) {
				if (ClassTag::unescape(tag.baScope).contains(QLatin1String(szSep))) {
					m_hashSeparators.insert(tag.baLanguage.toByteArray(),
						QLatin1String(szSep));
					break;
				}
			}
		}

		if (tag.baTyperef.contains(ANON)) {
			m_setAnonUsed.insert(ClassQuery::nameKey(
				referredType(tag.baTyperef)));
		}

		if (tag.baKind == "typedef") {
			const QString sTarget = referredType(tag.baTyperef);
			if (sTarget.isEmpty())
				return;

			listTypedefs.append({ joinKeys(
				ClassQuery::nameKey(ClassTag::unescape(tag.baScope)),
				ClassQuery::nameKey(ClassTag::unescape(tag.baName))),
				displayName(tag), sTarget });
			return;
		}

		if (!isDefinitionKind(tag.baKind))
			return;

		const QString sKey = joinKeys(
			ClassQuery::nameKey(ClassTag::unescape(tag.baScope)),
			ClassQuery::nameKey(ClassTag::unescape(tag.baName)));
		m_hashByKey.insert(sKey, m_listTypes.size());
		m_hashByLast.insert(lastKeyPart(sKey), m_listTypes.size());
		m_listTypes.append({ sKey, baLine,
			!tag.baInherits.isEmpty() || !tag.baMixin.isEmpty() });
		if (tag.baName.startsWith(ANON) && isOwnerKind(tag.baScopeKind))
			m_setAnonInner.insert(sKey);
	});

	// The type may follow its typedef
	for (const Typedef& type : std::as_const(listTypedefs)) {
		if (m_bCancel)
			return;

		// The usual "typedef struct foo foo" gives nothing new, and must not lead
		// to another foo
		const QString sScope = parentKey(type.sKey);
		if (!type.sTarget.startsWith(SEP) &&
			joinKeys(sScope, ClassQuery::nameKey(type.sTarget)) == type.sKey &&
			(sScope.isEmpty() || m_hashByKey.contains(type.sKey))) {
			continue;
		}

		const QList<qsizetype> listFound = resolve(type.sTarget, type.sKey);
		QSet<QString> setKeys;
		for (qsizetype nIndex : listFound)
			setKeys.insert(m_listTypes.at(nIndex).sKey);

		// A typedef in a header may come more than once
		for (const QString& sKey : std::as_const(setKeys)) {
			if (!m_hashTypedefs.contains(type.sKey, sKey))
				m_hashTypedefs.insert(type.sKey, sKey);
		}
		const QString sTargetKey = ClassQuery::nameKey(type.sTarget);
		if (lastKeyPart(sTargetKey).startsWith(QLatin1String(ANON)))
			m_hashAnonNames.insert(sTargetKey, type.sName);
	}
}

/**
 * Gives the full name of a tag in the notation of its language.
 * @param	tag	The tag
 * @return	The name
 */
QString ClassScan::displayName(const ClassTag& tag) const
{
	const QString sName = ClassTag::unescape(tag.baName);

	if (tag.baScope.isEmpty())
		return sName;

	return ClassTag::unescape(tag.baScope) + m_hashSeparators.value(
		tag.baLanguage.toByteArray(), defaultSeparator(tag.baLanguage)) + sName;
}

/**
 * @param	baFile	The file of a tag
 * @return	Its path; relative ones belong to the project directory, where Ctags ran
 */
QString ClassScan::absolutePath(QByteArrayView baFile) const
{
	const QString sFile = ClassTag::unescape(baFile);

	return QDir::isAbsolutePath(sFile) ? sFile :
		QDir::cleanPath(m_sDir + QLatin1Char('/') + sFile);
}

/**
 * @param	type	A type of the project
 * @return	A record with its full name, at its definition
 */
ClassRecord ClassScan::typeRecord(const TypeDef& type) const
{
	ClassTag tag;

	tag.parse(type.baLine);
	return { m_hashAnonNames.value(type.sKey, displayName(tag)),
		absolutePath(tag.baFile), tag.nLine, tag.text() };
}

/**
 * Adds a record to the results, unless it has the name, file and line of another
 * one. Signals and slots are found twice: as C++, and as Qt Meta Objects.
 * @param	rec	The record
 */
void ClassScan::add(const ClassRecord& rec)
{
	const QString sId = rec.sName + QLatin1Char('\n') + rec.sFile +
		QLatin1Char('\n') + QString::number(rec.nLine);

	if (m_setSeen.contains(sId))
		return;

	m_setSeen.insert(sId);
	m_listRecords.append(rec);
}

/**
 * Finds the class that the members of a type belong to. The members of an unnamed
 * structure, union or enumeration are used like members of the class around it,
 * unless something is declared with the unnamed type.
 * @param	sKey	The key of a type
 * @return	The key of the class, the same one for all other types
 */
QString ClassScan::innerOwner(const QString& sKey) const
{
	QString sOwner = sKey;

	while (m_setAnonInner.contains(sOwner) && !m_setAnonUsed.contains(sOwner))
		sOwner = parentKey(sOwner);

	return sOwner;
}

/**
 * Gives the full name of the class that a member belongs to.
 * @param	sScope	The scope of the member, as Ctags writes it
 * @return	The name
 */
QString ClassScan::ownerName(const QString& sScope) const
{
	const QString sKey = ClassQuery::nameKey(sScope);
	const QString sOwner = innerOwner(sKey);
	QString sName = sScope;

	// Cut off the unnamed types
	for (QString sCut = sKey; sCut != sOwner; sCut = parentKey(sCut)) {
		sName = sName.left(sName.lastIndexOf(QLatin1String(ANON)));
		while (sName.endsWith(QLatin1Char(':')) || sName.endsWith(QLatin1Char('.')) ||
			sName.endsWith(QLatin1Char('\\'))) {
			sName.chop(1);
		}
	}

	return m_hashAnonNames.value(sOwner, sName);
}

/**
 * @param	pattern	The text of the query
 * @return	The keys of the types that matching typedefs stand for
 */
QSet<QString> ClassScan::typedefTargets(const NamePattern& pattern) const
{
	QSet<QString> setKeys;

	for (auto itr = m_hashTypedefs.constBegin(); itr != m_hashTypedefs.constEnd();
		++itr) {
		if (pattern.matches(itr.key()))
			setKeys.insert(itr.value());
	}

	return setKeys;
}

/**
 * @param	tag	The tag of a type
 * @return	The names of its parents, as they are written
 */
QStringList ClassScan::parentsOf(const ClassTag& tag) const
{
	return ClassQuery::splitParents(ClassTag::unescape(tag.baInherits)) +
		ClassQuery::splitMixins(ClassTag::unescape(tag.baMixin));
}

/**
 * Finds types by their full name.
 * @param	sKey	The key of a type or of a typedef
 * @param	sExcept	The key of a type that does not count
 * @return	The indexes of the types, in the order of the file
 */
QList<qsizetype> ClassScan::typesOf(const QString& sKey,
	const QString& sExcept) const
{
	QList<qsizetype> listResult;

	if (sKey != sExcept)
		listResult = m_hashByKey.values(sKey);
	if (listResult.isEmpty()) {
		const QStringList slTargets = m_hashTypedefs.values(sKey);
		for (const QString& sTarget : slTargets) {
			if (sTarget != sExcept)
				listResult += m_hashByKey.values(sTarget);
		}
	}

	std::sort(listResult.begin(), listResult.end());
	return listResult;
}

/**
 * Finds the types that the name of a parent stands for. The name is looked up from
 * the scope of the child outwards, and then among the last parts of all names.
 * @param	sParent	The name, as it is written
 * @param	sChild	The key of the child, which is never its own parent
 * @return	The indexes of the types; several if the name is not clear, none if the
 *			type is not part of the project
 */
QList<qsizetype> ClassScan::resolve(const QString& sParent,
	const QString& sChild) const
{
	const QString sKey = ClassQuery::nameKey(sParent);

	if (sKey.isEmpty())
		return {};

	if (sParent.startsWith(SEP))
		return typesOf(sKey, sChild);

	for (QString sScope = parentKey(sChild); ; sScope = parentKey(sScope)) {
		const QList<qsizetype> listFound = typesOf(joinKeys(sScope, sKey), sChild);
		if (!listFound.isEmpty())
			return listFound;
		if (sScope.isEmpty())
			break;
	}

	QList<qsizetype> listFound = m_hashByLast.values(lastKeyPart(sKey));
	listFound.removeIf([&](qsizetype nIndex) {
		const QString& sFound = m_listTypes.at(nIndex).sKey;
		return sFound == sChild || !sFound.endsWith(sKey);
	});
	std::sort(listFound.begin(), listFound.end());
	return listFound;
}

/**
 * Finds the direct parents of the matching classes. A parent that is not part of
 * the project is shown as it is written, at the line of the child.
 * @param	pattern	The text of the query
 */
void ClassScan::findParents(const NamePattern& pattern)
{
	const QSet<QString> setTypedefs = typedefTargets(pattern);

	for (const TypeDef& type : std::as_const(m_listTypes)) {
		if (m_bCancel)
			return;
		if (!type.bParents || (!pattern.matches(type.sKey) &&
			!setTypedefs.contains(type.sKey))) {
			continue;
		}

		ClassTag tag;
		tag.parse(type.baLine);
		const QStringList slParents = parentsOf(tag);
		for (const QString& sParent : slParents) {
			const QList<qsizetype> listFound = resolve(sParent, type.sKey);
			if (listFound.size() > 1) {
				qCDebug(lcClassQuery) << "parent" << sParent << "of" << type.sKey
					<< "fits" << listFound.size() << "classes";
			}

			for (qsizetype nIndex : listFound)
				add(typeRecord(m_listTypes.at(nIndex)));
			if (listFound.isEmpty())
				add({ sParent, absolutePath(tag.baFile), tag.nLine, tag.text() });
		}
	}
}

/**
 * Finds the direct children of the matching classes. The text also matches the
 * names of parents that are not part of the project.
 * @param	pattern	The text of the query
 */
void ClassScan::findChildren(const NamePattern& pattern)
{
	const QSet<QString> setTypedefs = typedefTargets(pattern);

	const auto isParent = [&](const QString& sParent, const QString& sChild) {
		const QList<qsizetype> listFound = resolve(sParent, sChild);
		if (listFound.isEmpty())
			return pattern.matches(ClassQuery::nameKey(sParent));

		return std::any_of(listFound.begin(), listFound.end(), [&](qsizetype n) {
			const QString& sKey = m_listTypes.at(n).sKey;
			return pattern.matches(sKey) || setTypedefs.contains(sKey);
		});
	};

	for (const TypeDef& type : std::as_const(m_listTypes)) {
		if (m_bCancel)
			return;
		if (!type.bParents)
			continue;

		ClassTag tag;
		tag.parse(type.baLine);
		const QStringList slParents = parentsOf(tag);
		if (std::any_of(slParents.begin(), slParents.end(),
			[&](const QString& s) { return isParent(s, type.sKey); })) {
			add(typeRecord(type));
		}
	}
}

/**
 * Keeps a tag that may be a result of a query for members (see addMembers()).
 * @param	tag			The tag
 * @param	sScopeKey	The key of its scope
 * @param	sName		The name in the record
 */
void ClassScan::collectMember(const ClassTag& tag, const QString& sScopeKey,
	const QString& sName)
{
	// Ctags made up the name of an unnamed type
	if (tag.baName.startsWith(ANON))
		return;

	m_listMembers.append({ { sName, absolutePath(tag.baFile), tag.nLine, tag.text() },
		ClassTag::unescape(tag.baName), sScopeKey,
		tag.baKind == "function" && !tag.bAccess });
}

/**
 * Determines whether a method is declared in its class, so that the function is
 * the definition outside of the class. After "using namespace", the scope of the
 * function lacks the name of the namespace.
 * @param	member	A function without an access
 * @return	true if there is a prototype
 */
bool ClassScan::isDeclared(const Member& member) const
{
	const QStringList slClasses = m_hashPrototypes.values(
		prototypeId(member.sMember, member.sScopeKey));

	return std::any_of(slClasses.begin(), slClasses.end(), [&](const QString& s) {
		return s.endsWith(member.sScopeKey);
	});
}

/**
 * Adds the members that were collected to the results. A method is listed once, at
 * its declaration.
 */
void ClassScan::addMembers()
{
	for (const Member& member : std::as_const(m_listMembers)) {
		if (m_bCancel)
			return;
		if (!member.bDefinition || !isDeclared(member))
			add(member.rec);
	}
}

/**
 * Finds the members of the matching classes.
 * @param	pattern	The text of the query
 */
void ClassScan::findMembers(const NamePattern& pattern)
{
	const QSet<QString> setTypedefs = typedefTargets(pattern);
	QHash<QByteArray, QString> hashKeys;
	QHash<QString, bool> hashWanted;

	eachTag([&](const ClassTag& tag, const QByteArray&) {
		if (!isOwnerKind(tag.baScopeKind))
			return;

		// The same scopes come again and again
		const QByteArray baScope = tag.baScope.toByteArray();
		auto itrKey = hashKeys.constFind(baScope);
		if (itrKey == hashKeys.constEnd()) {
			const QString sKey = ClassQuery::nameKey(ClassTag::unescape(baScope));
			const QString sOwner = innerOwner(sKey);
			itrKey = hashKeys.insert(baScope, sKey);
			hashWanted.insert(sKey, pattern.matches(sOwner) ||
				setTypedefs.contains(sOwner));
		}

		if (tag.baKind == "prototype") {
			m_hashPrototypes.insert(prototypeId(ClassTag::unescape(tag.baName),
				*itrKey), *itrKey);
		}
		if (hashWanted.value(*itrKey))
			collectMember(tag, *itrKey, ClassTag::unescape(tag.baName));
	});
	addMembers();
}

/**
 * Finds the classes that have a member. The name of a class before that of the
 * member, as in "Dog::bark", leaves only the classes that fit.
 * @param	sText	The name of the member
 * @param	bCase	true if the case matters
 */
void ClassScan::findOwner(const QString& sText, bool bCase)
{
	const Qt::CaseSensitivity cs = bCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
	const QByteArray baText = sText.toUtf8();

	// The classes that the text before a member stands for
	struct Owner
	{
		NamePattern pattern;
		QSet<QString> setTypedefs;
	};
	QHash<QString, Owner> hashOwners;

	eachTag([&](const ClassTag& tag, const QByteArray&) {
		// Leaves out most names before they are decoded, unless they have escapes
		if (bCase && !tag.baName.contains('\\') && !baText.endsWith(tag.baName))
			return;
		if (!isOwnerKind(tag.baScopeKind))
			return;

		// The text is not split, as "operator std::string" is one name
		const QString sName = ClassTag::unescape(tag.baName);
		if (!sText.endsWith(sName, cs))
			return;
		QString sClass = sText.chopped(sName.size()).trimmed();
		const bool bClass = !sClass.isEmpty();
		if (bClass) {
			if (sClass.endsWith(SEP))
				sClass.chop(SEP.size());
			else if (sClass.endsWith(QLatin1Char('.')) ||
				sClass.endsWith(QLatin1Char('\\')))
				sClass.chop(1);
			else
				return;
		}

		// Another class may have the prototype: see isDeclared()
		const QString sScope = ClassTag::unescape(tag.baScope);
		const QString sKey = ClassQuery::nameKey(sScope);
		if (tag.baKind == "prototype")
			m_hashPrototypes.insert(prototypeId(sName, sKey), sKey);

		if (bClass) {
			auto itr = hashOwners.constFind(sClass);
			if (itr == hashOwners.constEnd()) {
				const NamePattern pattern(sClass, bCase);
				itr = hashOwners.insert(sClass, { pattern, typedefTargets(pattern) });
			}

			const QString sOwner = innerOwner(sKey);
			if (!itr->pattern.matches(sOwner) && !itr->setTypedefs.contains(sOwner))
				return;
		}
		collectMember(tag, sKey, ownerName(sScope));
	});
	addMembers();
}

} // namespace

/**
 * Reads a line of the class data. Fields can come in any order, and unknown ones
 * are ignored.
 * @param	baLine	The line, without the line break
 * @return	true if successful, false if the line is damaged
 */
bool ClassTag::parse(QByteArrayView baLine)
{
	const qsizetype nNameEnd = baLine.indexOf('\t');
	const qsizetype nFileEnd = nNameEnd <= 0 ? -1 : baLine.indexOf('\t', nNameEnd + 1);
	if (nFileEnd < 0)
		return false;

	baName = baLine.first(nNameEnd);
	baFile = baLine.sliced(nNameEnd + 1, nFileEnd - nNameEnd - 1);

	// The address is a pattern, which may hold tabs and ;", or a line number
	qsizetype nPos = nFileEnd + 1;
	if (nPos < baLine.size() && baLine.at(nPos) == '/') {
		const qsizetype nStart = ++nPos;
		while (nPos < baLine.size() && baLine.at(nPos) != '/')
			nPos += baLine.at(nPos) == '\\' ? 2 : 1;
		if (nPos >= baLine.size())
			return false;

		baPattern = baLine.sliced(nStart, nPos - nStart);
		nPos++;
	}
	else {
		while (nPos < baLine.size() && baLine.at(nPos) >= '0' && baLine.at(nPos) <= '9')
			nPos++;
	}
	if (!baLine.sliced(nPos).startsWith(";\"\t"))
		return false;
	nPos += 3;

	while (nPos <= baLine.size()) {
		qsizetype nEnd = baLine.indexOf('\t', nPos);
		if (nEnd < 0)
			nEnd = baLine.size();
		const QByteArrayView baField = baLine.sliced(nPos, nEnd - nPos);
		nPos = nEnd + 1;

		const qsizetype nColon = baField.indexOf(':');
		if (nColon < 0)
			continue;

		const QByteArrayView baKey = baField.first(nColon);
		const QByteArrayView baValue = baField.sliced(nColon + 1);
		if (baKey == "kind") {
			baKind = baValue;
		}
		else if (baKey == "line") {
			nLine = baValue.toUInt();
		}
		else if (baKey == "language") {
			baLanguage = baValue;
		}
		else if (baKey == "scope") {
			const qsizetype nSep = baValue.indexOf(':');
			if (nSep >= 0) {
				baScopeKind = baValue.first(nSep);
				baScope = baValue.sliced(nSep + 1);
			}
		}
		else if (baKey == "inherits") {
			baInherits = baValue;
		}
		else if (baKey == "mixin") {
			baMixin = baValue;
		}
		else if (baKey == "typeref") {
			baTyperef = baValue;
		}
		else if (baKey == "access") {
			bAccess = true;
		}
	}

	return nLine > 0 && !baKind.isEmpty();
}

/**
 * @return	The text of the line, taken from the pattern, without the white space
 *			around it. It is cut if the line is very long
 */
QString ClassTag::text() const
{
	QByteArray baText;
	QByteArrayView ba = baPattern;

	if (ba.startsWith('^'))
		ba = ba.sliced(1);

	// A dollar sign of the text itself has a backslash, while an even number of
	// them are backslashes of the text, as at the end of a line in a macro
	if (ba.endsWith('$')) {
		qsizetype nSlashes = 0;
		while (nSlashes + 1 < ba.size() && ba.at(ba.size() - 2 - nSlashes) == '\\')
			nSlashes++;
		if (nSlashes % 2 == 0)
			ba.chop(1);
	}

	baText.reserve(ba.size());
	for (qsizetype i = 0; i < ba.size(); i++) {
		if (ba.at(i) == '\\' && i + 1 < ba.size())
			i++;
		baText += ba.at(i);
	}

	return QString::fromUtf8(baText).trimmed();
}

/**
 * Undoes the escapes that Ctags uses in names and fields.
 * @param	baField	The field
 * @return	The decoded text
 */
QString ClassTag::unescape(QByteArrayView baField)
{
	if (!baField.contains('\\'))
		return QString::fromUtf8(baField);

	QByteArray baResult;
	baResult.reserve(baField.size());
	for (qsizetype i = 0; i < baField.size(); i++) {
		if (baField.at(i) != '\\' || i + 1 >= baField.size()) {
			baResult += baField.at(i);
			continue;
		}

		const char c = baField.at(++i);
		bool bOk = false;
		switch (c) {
		case 't':
			baResult += '\t';
			break;
		case 'n':
			baResult += '\n';
			break;
		case 'r':
			baResult += '\r';
			break;
		case 'x':
			if (i + 2 < baField.size()) {
				const int nCode = baField.sliced(i + 1, 2).toInt(&bOk, 16);
				if (bOk) {
					baResult += char(nCode);
					i += 2;
				}
			}
			if (!bOk)
				baResult += "\\x";
			break;
		default:
			baResult += c;
		}
	}

	return QString::fromUtf8(baResult);
}

/**
 * Class constructor.
 * @param	pParent	The parent object
 */
ClassQuery::ClassQuery(QObject* pParent) : QThread(pParent)
{
}

/**
 * Class destructor. Stops a running query and waits for the thread.
 */
ClassQuery::~ClassQuery()
{
	cancel();
}

/**
 * Begins a query. A query that is running is cancelled first.
 * @param	sPath	The path of the class data (ClassIndex::filePath())
 * @param	nType	The query (see Type)
 * @param	sText	The name of a class; for Owner that of a member, which can have
 *					the name of its class before it
 * @param	bCase	true if the case matters, false otherwise
 * @return	The number of the query, for done(). A queued done() of an older query
 *			has another number
 */
uint ClassQuery::start(const QString& sPath, uint nType, const QString& sText,
	bool bCase)
{
	cancel();

	m_sPath = sPath;
	m_nType = nType;
	m_sText = sText.trimmed();
	m_bCase = bCase;
	m_bCancel = false;
	m_bFailed = false;
	m_listRecords.clear();
	m_nQuery++;

	qCDebug(lcClassQuery) << "query" << m_nQuery << "type" << nType << "text"
		<< m_sText << "case" << bCase << "file" << sPath;
	QThread::start();
	return m_nQuery;
}

/**
 * Stops a running query and waits for the thread, which looks for this at each
 * line.
 */
void ClassQuery::cancel()
{
	m_bCancel = true;
	wait();
}

/**
 * Runs the query.
 */
void ClassQuery::run()
{
	ClassScan scan(m_sPath, m_bCancel);
	QElapsedTimer timer;

	timer.start();
	m_bFailed = !scan.open();
	if (!m_bFailed) {
		scan.readTypes();
		if (scan.m_nDamaged > 0)
			qCWarning(lcClassQuery) << "damaged lines skipped:" << scan.m_nDamaged;

		switch (m_nType) {
		case Members:
			scan.findMembers(NamePattern(m_sText, m_bCase));
			break;
		case Owner:
			scan.findOwner(m_sText, m_bCase);
			break;
		case Parents:
			scan.findParents(NamePattern(m_sText, m_bCase));
			break;
		case Children:
			scan.findChildren(NamePattern(m_sText, m_bCase));
			break;
		default:
			qCWarning(lcClassQuery) << "unknown query type" << m_nType;
		}
	}

	m_bFailed = m_bFailed || scan.m_bFailed;
	if (m_bCancel) {
		qCDebug(lcClassQuery) << "query" << m_nQuery << "cancelled";
		return;
	}

	m_listRecords = scan.m_listRecords;
	qCDebug(lcClassQuery) << "query" << m_nQuery << "type" << m_nType << "text"
		<< m_sText << "lines" << scan.m_nLines << "definitions" << scan.types()
		<< "records" << m_listRecords.size() << "time" << timer.elapsed() << "ms";
	emit done(m_nQuery);
}

/**
 * Makes names of all languages comparable. A name is split at "::", "." and "\";
 * text in angle brackets is left out.
 * @param	sName	The name, such as "zoo::Tmpl<int>" or "zoo.Dog"
 * @return	The parts, each with "::" before it ("::zoo::Tmpl"), empty for a name
 *			without parts
 */
QString ClassQuery::nameKey(const QString& sName)
{
	QString sKey, sPart;
	int nDepth = 0;

	const auto endPart = [&]() {
		sPart = sPart.trimmed();
		if (!sPart.isEmpty())
			sKey += SEP + sPart;
		sPart.clear();
	};

	for (qsizetype i = 0; i < sName.size(); i++) {
		const QChar ch = sName.at(i);

		if (ch == QLatin1Char('<')) {
			nDepth++;
		}
		else if (ch == QLatin1Char('>')) {
			nDepth = std::max(nDepth - 1, 0);
		}
		else if (nDepth > 0) {
			continue;
		}
		else if (ch == QLatin1Char('.') || ch == QLatin1Char('\\')) {
			endPart();
		}
		else if (ch == QLatin1Char(':') && i + 1 < sName.size() &&
			sName.at(i + 1) == QLatin1Char(':')) {
			endPart();
			i++;
		}
		else {
			sPart += ch;
		}
	}

	endPart();
	return sKey;
}

/**
 * @param	sName	The full name of a class
 * @return	Its last part, without text in angle brackets: "Tmpl" for
 *			"zoo::Tmpl<int>"
 */
QString ClassQuery::lastPart(const QString& sName)
{
	return lastKeyPart(nameKey(sName));
}

/**
 * Splits a list of parents at the commas outside of brackets. Entries such as
 * "metaclass=M" in Python are no parents.
 * @param	sInherits	The list, such as "QDialog,Base<int,a>"
 * @return	The names
 */
QStringList ClassQuery::splitParents(const QString& sInherits)
{
	QStringList slResult;
	QString sPart;
	int nDepth = 0;

	const auto endPart = [&]() {
		sPart = sPart.trimmed();
		const qsizetype nEqual = sPart.indexOf(QLatin1Char('='));
		const bool bOption = nEqual > 0 &&
			std::all_of(sPart.begin(), sPart.begin() + nEqual, [](QChar ch) {
				return ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch.isSpace();
			});
		if (!sPart.isEmpty() && !bOption)
			slResult << sPart;
		sPart.clear();
	};

	for (const QChar ch : sInherits) {
		if (ch == QLatin1Char(',') && nDepth == 0) {
			endPart();
			continue;
		}

		if (QStringLiteral("<([").contains(ch))
			nDepth++;
		else if (QStringLiteral(">)]").contains(ch))
			nDepth = std::max(nDepth - 1, 0);
		sPart += ch;
	}

	endPart();
	return slResult;
}

/**
 * @param	sMixin	The modules mixed into a Ruby class, such as "include:M"
 * @return	The names of the modules
 */
QStringList ClassQuery::splitMixins(const QString& sMixin)
{
	QStringList slResult = splitParents(sMixin);

	for (QString& sName : slResult) {
		const qsizetype nColon = sName.indexOf(QLatin1Char(':'));
		if (nColon > 0 && sName.mid(nColon, 2) != SEP)
			sName = sName.mid(nColon + 1);
	}

	return slResult;
}
