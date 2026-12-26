Name:           kscope2
Version:        2.2.1
Release:        0
Summary:        Source-editing environment for large C projects
License:        BSD-2-Clause AND GFDL-1.1-no-invariants-or-later
Group:          Development/Tools/Other
URL:            https://github.com/termim/kscope2
Source0:        %{url}/releases/download/v%{version}/%{name}-%{version}.tar.gz
BuildRequires:  gcc-PIE
BuildRequires:  gcc-c++
BuildRequires:  hicolor-icon-theme
BuildRequires:  kf6-extra-cmake-modules
BuildRequires:  ninja
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6TextEditor)
BuildRequires:  cmake(KF6XmlGui)
BuildRequires:  cmake(Qt6Svg)
BuildRequires:  cmake(Qt6Widgets)
# For the tests
BuildRequires:  AppStream
BuildRequires:  cscope
BuildRequires:  dejavu-fonts
BuildRequires:  desktop-file-utils
BuildRequires:  gettext-tools
BuildRequires:  glibc-locale
BuildRequires:  graphviz
BuildRequires:  groff
BuildRequires:  libQt6Svg6
BuildRequires:  make
BuildRequires:  python3
BuildRequires:  universal-ctags
BuildRequires:  cmake(Qt6Test)
Requires:       cscope
# The SVG plugin draws the pictures of the program
Requires:       libQt6Svg6
Recommends:     (universal-ctags or ctags)
Recommends:     graphviz
Recommends:     kf6-breeze-icons
Recommends:     make

%description
KScope2 is a source-editing environment for C and C-style languages. It
combines the Kate editor component with Cscope, Ctags and Graphviz.

%prep
%autosetup -p1

%build
# The macro switches the tests off, and has no immediate binding, unlike %%cmake
%cmake_kf6 -DBUILD_TESTING:BOOL=ON \
    -DCMAKE_EXE_LINKER_FLAGS:STRING="-Wl,--as-needed -Wl,--no-undefined -Wl,-z,now"
%kf6_build

%install
%kf6_install
# Installed by %%license and %%doc below
rm %{buildroot}%{_datadir}/doc/%{name}/{AUTHORS,LICENSE,LICENSE.FDL}
# The documents of a package are in another directory here, so the link to the handbook is
# made again
rm %{buildroot}%{_datadir}/doc/%{name}/manual
rmdir %{buildroot}%{_datadir}/doc/%{name}
mkdir -p %{buildroot}%{_datadir}/doc/packages/%{name}
ln -s ../../../%{name}/handbook %{buildroot}%{_datadir}/doc/packages/%{name}/manual
%find_lang %{name}

%check
export LANG=en_US.UTF-8
# One test at a time: some depend on the time that a step takes. The tests with the label
# "tools" compare the output of exact versions of cscope, ctags and dot.
ctest --test-dir %{__builddir} -LE tools --output-on-failure --no-tests=error --timeout 300

%files -f %{name}.lang
%license LICENSE LICENSE.FDL
%doc AUTHORS ChangeLog NEWS
%{_bindir}/%{name}
%{_datadir}/applications/io.github.termim.kscope2.desktop
%{_datadir}/icons/hicolor/scalable/apps/%{name}.svg
%{_datadir}/metainfo/io.github.termim.kscope2.metainfo.xml
%{_mandir}/man1/%{name}.1%{?ext_man}
# The program looks for its handbook here
%{_datadir}/%{name}/
# A link to the handbook
%{_datadir}/doc/packages/%{name}/manual

%changelog
