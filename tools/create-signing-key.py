"""Create one local Android release key. Credentials are never printed."""
import os
from pathlib import Path
import secrets
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def main():
    folder = ROOT / "signing"
    key = folder / "vulkantest-release.jks"
    properties = folder / "local.properties"
    for path in [key, properties]:
        if subprocess.run(["git", "check-ignore", "--quiet", str(path)], cwd=ROOT).returncode:
            raise SystemExit("Refusing to create credentials: signing/ is not ignored by Git")
    if key.exists() or properties.exists():
        if key.exists() and properties.exists():
            print("Existing signing key kept; no files changed")
            return
        raise SystemExit("Incomplete signing directory; refusing to overwrite existing files")
    java = os.environ.get("JAVA_HOME", r"C:\Program Files\Android\Android Studio\jbr")
    executable = Path(java) / "bin" / ("keytool.exe" if os.name == "nt" else "keytool")
    keytool = str(executable) if executable.is_file() else shutil.which("keytool")
    if not keytool:
        raise SystemExit("keytool not found; configure JAVA_HOME")
    folder.mkdir(exist_ok=True)
    password = secrets.token_urlsafe(36)
    environment = os.environ.copy()
    environment["VULKANTEST_NEW_KEY_PASSWORD"] = password
    subprocess.run([keytool, "-genkeypair", "-noprompt", "-keystore", str(key),
                    "-storetype", "PKCS12", "-alias", "vulkantest-release", "-keyalg", "RSA",
                    "-keysize", "3072", "-validity", "10000", "-dname", "CN=VulkanTest",
                    "-storepass:env", "VULKANTEST_NEW_KEY_PASSWORD",
                    "-keypass:env", "VULKANTEST_NEW_KEY_PASSWORD"], env=environment, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    properties.write_text("storeFile=signing/vulkantest-release.jks\n"
                          f"storePassword={password}\nkeyAlias=vulkantest-release\nkeyPassword={password}\n",
                          encoding="utf-8")
    if os.name != "nt":
        folder.chmod(0o700)
        key.chmod(0o600)
        properties.chmod(0o600)
    print("Created signing/vulkantest-release.jks and signing/local.properties (Git-ignored)")
    print("Keep an independent backup of both files")


if __name__ == "__main__":
    main()
