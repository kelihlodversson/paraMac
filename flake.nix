{
  description = "ParaMac build tools for the pt/OS port";

  inputs = {
    self.submodules = true;
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-25.11";
  };

  outputs = inputs@{ flake-parts, ... }:
    flake-parts.lib.mkFlake { inherit inputs; } {
      systems =
        [ "x86_64-linux" "aarch64-linux" "x86_64-darwin" "aarch64-darwin" ];
      perSystem = { self', pkgs, ... }: {
        packages.default = self'.packages.host-generators;
        packages.host-generators = pkgs.stdenv.mkDerivation {
          pname = "paramac-host-generators";
          version = "0.1.0";
          src = ./.;
          nativeBuildInputs = with pkgs; [ cmake git ninja ];
          cmakeFlags = [ "-DPARAMAC_HOST_TOOLS_ONLY=ON" ];
        };

        devShells.default = pkgs.mkShell {
          inputsFrom = [ self'.packages.host-generators ];
          packages = with pkgs; [
            bison perl ruby python3 pkg-config
            readline libpng tracy asio nlohmann_json
          ];
          TRACY_SOURCE_DIR = "${pkgs.tracy.src}";
          hardeningDisable = [ "all" ];
        };
      };
    };
}
