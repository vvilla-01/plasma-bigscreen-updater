Name:           plasma-bigscreen-updater
Version:        1.0.1
Release:        1%{?dist}
Summary:        Remote-friendly system updates for Plasma Bigscreen

License:        Unlicense
URL:            https://github.com/vvilla-01/plasma-bigscreen-updater
Source0:        %{url}/archive/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Quick)
BuildRequires:  cmake(Qt6QuickControls2)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  desktop-file-utils

Requires:       PackageKit
# QML is embedded in the binary, so the generator cannot see these imports.
Requires:       qt6qml(org.kde.bigscreen)
Requires:       qt6qml(org.kde.desktop)
Requires:       qt6qml(org.kde.kirigami)
Requires:       qt6qml(QtQuick.Controls)
Requires:       qt6qml(QtQuick.Layouts)

%description
Checks for Fedora system updates and downloads them for offline installation
through PackageKit. The full-screen Plasma Bigscreen interface can be driven
with the directional pad, OK and Back.

%prep
%autosetup

%build
%cmake
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/io.github.vvilla_01.PlasmaBigscreenUpdater.desktop

%files
%license LICENSE
%doc README.md
%{_bindir}/%{name}
%{_datadir}/applications/io.github.vvilla_01.PlasmaBigscreenUpdater.desktop

%changelog
* Fri Dec 11 2026 plasma-bigscreen-updater - 1.0.1-1
- Dedicate the project to the public domain under The Unlicense

* Fri Dec 11 2026 plasma-bigscreen-updater - 1.0.0-1
- Initial release
