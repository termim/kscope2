Name:           kscope2
Version:        2.2.1
Release:        1%{?dist}
Summary:        Source-editing environment for large C projects

License:        BSD-2-Clause AND GFDL-1.1-no-invariants-or-later
URL:            https://github.com/termim/kscope2
Source0:        %{url}/releases/download/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  extra-cmake-modules
BuildRequires:  kf6-rpm-macros
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6TextEditor)
BuildRequires:  cmake(KF6XmlGui)
BuildRequires:  cmake(Qt6Svg)
BuildRequires:  cmake(Qt6Widgets)
# For the tests
BuildRequires:  cmake(Qt6Test)
BuildRequires:  appstream
BuildRequires:  cscope
BuildRequires:  ctags
BuildRequires:  dejavu-sans-fonts
BuildRequires:  desktop-file-utils
BuildRequires:  gettext
BuildRequires:  glibc-langpack-en
BuildRequires:  graphviz
BuildRequires:  groff-base
BuildRequires:  make
BuildRequires:  python3
BuildRequires:  qt6-qtsvg

Requires:       cscope
Requires:       hicolor-icon-theme
# The SVG plugin draws the pictures of the program
Requires:       qt6-qtsvg%{?_isa}
Recommends:     breeze-icon-theme
Recommends:     ctags
Recommends:     graphviz
Recommends:     make

%description
KScope2 is a source-editing environment for C and C-style languages. It
combines the Kate editor component with Cscope, Ctags and Graphviz.

%prep
%autosetup -p1

%build
# The macro switches the tests off
%cmake_kf6 -G Ninja -DBUILD_TESTING:BOOL=ON
%cmake_build

%install
%cmake_install
# Installed by %%license and %%doc below
rm %{buildroot}%{_datadir}/doc/%{name}/{AUTHORS,LICENSE,LICENSE.FDL}
%find_lang %{name}

%check
export LANG=en_US.UTF-8
# One test at a time: some depend on the time that a step takes. The tests with the label
# "tools" compare the output of exact versions of cscope, ctags and dot.
ctest --test-dir %{__cmake_builddir} -LE tools --output-on-failure --no-tests=error --timeout 300

%files -f %{name}.lang
%license LICENSE LICENSE.FDL
%doc AUTHORS ChangeLog NEWS
%{_bindir}/%{name}
%{_datadir}/applications/io.github.termim.kscope2.desktop
%{_datadir}/icons/hicolor/scalable/apps/%{name}.svg
%{_metainfodir}/io.github.termim.kscope2.metainfo.xml
%{_mandir}/man1/%{name}.1*
# The program looks for its handbook here
%{_datadir}/%{name}/
# A link to the handbook
%{_datadir}/doc/%{name}/manual

%changelog
* Fri Dec 25 2026 Mikhail Terekhov <termim@gmail.com> - 2.2.1-1
- Update to version 2.2.1

* Thu Dec 24 2026 Mikhail Terekhov <termim@gmail.com> - 2.2.0-1
- Update to version 2.2.0

* Wed Dec 23 2026 Mikhail Terekhov <termim@gmail.com> - 2.1.0-1
- First package of KScope2
