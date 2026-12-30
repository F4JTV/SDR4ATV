# Releasing SDR4ATV

`.github/workflows/release.yml` builds the packages on the machines of GitHub,
with the scripts of this repository, and tries each of them except the Android
app: the program starts, transmits into a file and receives that file.

| Package | Built on |
|---|---|
| Windows installer and portable zip | Windows Server 2022, Visual Studio 2022, Qt from qt.io |
| `.deb` for Ubuntu 24.04 and 26.04 | each distribution, with its own Qt |
| AppImage | Ubuntu 22.04, Qt from qt.io |
| Android app (arm64) | Ubuntu 24.04, Qt from qt.io |

It runs after each push on `main` and for each pull request; the packages are at
the bottom of the page of the run (*Actions*). The first run takes long, an hour
or more for Windows: FFmpeg and other libraries are built once, then kept.

## The first time

1. Create an empty repository on GitHub: no README, no licence file.
2. In the folder of the sources:

   ```bash
   git init -b main
   git add .
   git update-index --chmod=+x build.sh make_deb.sh make_appimage.sh build_android.sh packaging/android/build_deps.sh tools/smoke_test.py tools/release_info.sh
   git commit -m "SDR4ATV 0.9.0"
   git remote add origin https://github.com/ACCOUNT/SDR4ATV.git
   git push -u origin main
   ```

   If GitHub refuses the push because of the workflow, the access token lacks the
   *workflow* permission; GitHub Desktop has it.
3. *Issues > Labels*: add the label `test report`, which the report form uses.
4. *Actions*: wait until all the jobs are green.

## The signing key of the Android app

Android installs an update only when it carries the signature of the version that
is there. The key must therefore be made once, **and kept**: without it, every
user has to remove the app before the next version. Until it is set, the app is
built for trying only and stays out of the releases.

```bash
keytool -genkeypair -keystore sdr4atv.keystore -alias sdr4atv -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=SDR4ATV"
base64 -w0 sdr4atv.keystore > sdr4atv.keystore.txt
```

On Windows, `keytool` is in the `bin` folder of the JDK, and the second line is, in
PowerShell:

```powershell
[Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\sdr4atv.keystore")) | Set-Content sdr4atv.keystore.txt
```

On GitHub, *Settings > Secrets and variables > Actions > New repository secret*:

| Secret | Value |
|---|---|
| `ANDROID_KEYSTORE_BASE64` | the content of `sdr4atv.keystore.txt` |
| `ANDROID_KEYSTORE_PASSWORD` | the password of the keystore |
| `ANDROID_KEY_ALIAS` | `sdr4atv` |
| `ANDROID_KEY_PASSWORD` | only when the key has a password of its own |

Keep `sdr4atv.keystore` and its password in a safe place outside the repository, and
delete `sdr4atv.keystore.txt`.

## Each version

1. Write the version in `CMakeLists.txt` (`VERSION`, and `QT_ANDROID_VERSION_CODE`:
   1.2.3 is 10203), `vcpkg.json`, `packaging/windows/sdr4atv.iss` and
   `packaging/org.sdr4atv.SDR4ATV.metainfo.xml`, and add its section to `CHANGELOG.md`:
   it becomes the text of the release. `tools/release_info.sh` checks all this.
2. Push, and wait until the run is green.
3. Push the tag, `v` and the version; `v1.2.3-beta1` works too:

   ```bash
   git tag v0.9.0
   git push origin v0.9.0
   ```
4. The workflow makes a **draft** under *Releases*, with the packages, their
   checksums and the text. Try the packages, then press *Publish release*. A
   version 0.x, or a tag with a suffix, is marked as a pre-release.
