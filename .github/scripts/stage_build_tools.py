from contextlib import nullcontext
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from Toolchain import apple_signing, macos_sign
from Toolchain.editor_package_contents import stage_build_tools
from Toolchain.versions import read_versions


def sign_tools(tools: Path) -> None:
    session = macos_sign.create_session(macos_sign.create_parser().parse_args([str(tools)]))
    with apple_signing.TemporaryKeychain() if session.certificate else nullcontext() as keychain:
        identity = apple_signing.AD_HOC_IDENTITY
        if keychain is not None:
            keychain.add_certificate(session.certificate, session.certificate_password)
            identity = apple_signing.select_identity(keychain.identities(), session.requested_identity).identifier
        targets = apple_signing.sign_nested_artifacts(
            tools,
            identity=identity,
            environment=session.environment,
            keychain=keychain.path if keychain else None,
            runtime_bundles=(tools / "Toolchain",),
        )
        for target in targets:
            apple_signing.verify_signature(target, session.environment)


def main() -> None:
    platform = {"win32": "windows", "darwin": "macos"}[sys.platform]
    tools = ROOT / "obj/build-tools/BuildTools"
    tools.mkdir(parents=True)
    stage_build_tools(ROOT, tools, platform, read_versions(ROOT / "versions.conf"))
    if platform == "macos":
        sign_tools(tools)


if __name__ == "__main__":
    main()
