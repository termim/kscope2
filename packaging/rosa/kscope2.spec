Summary:	Source-editing environment for large C projects
Name:		kscope2
Version:	2.2.0
Release:	1
License:	BSD-2-Clause and GFDL-1.1-no-invariants-or-later
Group:		Development/Other
Url:		https://github.com/termim/kscope2
Source0:	%{url}/releases/download/v%{version}/%{name}-%{version}.tar.gz
BuildRequires:	gcc-c++
BuildRequires:	extra-cmake-modules6
BuildRequires:	cmake(KF6Config)
BuildRequires:	cmake(KF6CoreAddons)
BuildRequires:	cmake(KF6I18n)
BuildRequires:	cmake(KF6TextEditor)
BuildRequires:	cmake(KF6XmlGui)
BuildRequires:	cmake(Qt6Svg)
BuildRequires:	cmake(Qt6Test)
BuildRequires:	cmake(Qt6Widgets)
# For the tests
BuildRequires:	appstream1.0
BuildRequires:	cscope
BuildRequires:	ctags
BuildRequires:	desktop-file-utils
BuildRequires:	fonts-ttf-dejavu
BuildRequires:	gettext
BuildRequires:	graphviz
BuildRequires:	groff-base
BuildRequires:	locales-en
BuildRequires:	python3
Requires:	cscope
Recommends:	breeze6-icon-theme
Recommends:	ctags
Recommends:	graphviz
Recommends:	make

%description
KScope2 is a source-editing environment for C and C-style languages. It
combines the Kate editor component with Cscope, Ctags and Graphviz.

%files -f %{name}.lang
%license LICENSE LICENSE.FDL
%doc AUTHORS ChangeLog NEWS
%{_bindir}/%{name}
%{_datadir}/applications/io.github.termim.kscope2.desktop
%{_datadir}/metainfo/io.github.termim.kscope2.metainfo.xml
%{_iconsdir}/hicolor/scalable/apps/%{name}.svg
%{_mandir}/man1/%{name}.1*
# The program looks for its handbook here
%{_datadir}/%{name}/
# A link to the handbook
%{_datadir}/doc/%{name}/manual

#----------------------------------------------------------------------------

%prep
%autosetup -p1

%build
%cmake_kde6
%make_build

%install
%make_install -C build
# Installed by the license and doc entries of the file list
rm %{buildroot}%{_datadir}/doc/%{name}/{AUTHORS,LICENSE,LICENSE.FDL}
%find_lang %{name}

%check
export LANG=en_US.UTF-8
# One test at a time: some depend on the time that a step takes. The tests with the label
# "tools" compare the output of exact versions of cscope, ctags and dot.
ctest --test-dir build -LE tools --output-on-failure --no-tests=error --timeout 300
