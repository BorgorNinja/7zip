{
  description = "7-Zip File Manager and GUI for Linux (Qt6 Widgets port)";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f system);
    in
    {
      packages = forAllSystems (system:
        let
          pkgs = import nixpkgs { inherit system; };
          sevenzip-qt = pkgs.callPackage ./default.nix {
            src = self;
          };
        in
        {
          inherit sevenzip-qt;
          default = sevenzip-qt;
        });

      apps = forAllSystems (system: {
        default = {
          type = "app";
          program = "${self.packages.${system}.default}/bin/7zFM";
        };
        z7g = {
          type = "app";
          program = "${self.packages.${system}.default}/bin/7zG";
        };
      });
    };
}
