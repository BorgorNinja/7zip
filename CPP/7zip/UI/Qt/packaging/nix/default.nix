{ lib
, stdenv
, qt6
, pkg-config
, shared-mime-info
, hicolor-icon-theme
, xdg-utils
, src ? ../../../../..
}:

stdenv.mkDerivation rec {
  pname = "7zip-qt";
  version = "26.06";

  inherit src;

  nativeBuildInputs = [
    pkg-config
    qt6.qtbase
    qt6.wrapQtAppsHook
  ];

  buildInputs = [
    qt6.qtbase
    qt6.qtsvg
    shared-mime-info
    hicolor-icon-theme
    xdg-utils
  ];

  dontUseQmakeConfigure = true;

  buildPhase = ''
    runHook preBuild
    make -C CPP/7zip/UI/Qt -j"$NIX_BUILD_CORES" \
      QMAKE=qmake \
      all
    runHook postBuild
  '';

  doCheck = true;
  checkPhase = ''
    runHook preCheck
    QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= \
      make -C CPP/7zip/UI/Qt check
    runHook postCheck
  '';

  installPhase = ''
    runHook preInstall
    DESTDIR="" PREFIX="$out" SKIP_UPDATE_DB=1 \
      ./CPP/7zip/UI/Qt/packaging/install.sh install
    runHook postInstall
  '';

  meta = with lib; {
    description = "7-Zip File Manager and GUI for Linux (Qt6 port of 7zFM and 7zG)";
    homepage = "https://www.7-zip.org/";
    license = with licenses; [ lgpl21Plus bsd3 bsd2 unfreeRedistributable ];
    platforms = platforms.linux;
    mainProgram = "7zFM";
  };
}
