{
  lib,
  gcc14Stdenv,
  hyprland,
  libinput,
  wayland,
  wayland-protocols,
  cairo,
  pango,
  lua5_5,
  re2,
}:
gcc14Stdenv.mkDerivation {
  pname = "virtual-desktops";
  version = "2.3.0";
  src = ./.;

  inherit (hyprland) nativeBuildInputs;

  buildInputs = [
    hyprland
    hyprland.dev
    libinput
    wayland
    wayland-protocols
    cairo
    pango
    lua5_5
    re2
  ]
  ++ hyprland.buildInputs;

  # Skip meson phases since we're using make
  configurePhase = "true";
  mesonConfigurePhase = "true";
  mesonBuildPhase = "true";
  mesonInstallPhase = "true";

  buildPhase = ''
    runHook preBuild
    make all
    runHook postBuild
  '';

  installPhase = ''
    runHook preInstall
    mkdir -p $out/lib
    cp virtual-desktops.so $out/lib/libvirtual-desktops.so
    runHook postInstall
  '';

  meta = with lib; {
    homepage = "https://github.com/nullified0x00/hyprland-virtual-desktops";
    description = "A plugin for the Hyprland compositor, implementing virtual-desktop functionality.";
    license = licenses.bsd3;
    platforms = platforms.linux;
  };
}
