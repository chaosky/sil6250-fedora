# Test the SIL6250 fingerprint reader

**English** | [简体中文](README.zh.md)

The test client runs in a separate process with a private copy of libfprint. It keeps the fingerprint template in memory for one session, so each new session requires fresh enrollment. The client does not use the system's fprintd service, PAM, or login authentication.

**Run the collection script as your regular user.** Never use sudo to run scripts, binaries, or private libraries from the working tree. During testing, only the installed client at `/usr/libexec/sil6250-test/sil6250-check` needs administrator privileges.

## Prepare the reader

Run the commands below from the project root. First follow the [kernel module instructions](../packaging/KERNEL.md). Keep the device node accessible only to root. Never make it world-writable.

The locally built RPM is unsigned. Check its origin, digests, file list, and scripts before installation. Look for unexpected services, replacements for system libraries, or installation scripts. Run the final command only after these checks and only if the test package is not already installed.

```bash
pkg=./dist/sil6250-test-0.1.0-2.fc44.x86_64.rpm
rpm -K "$pkg"
rpm -qpl "$pkg"
rpm -qp --scripts "$pkg"
sudo dnf install "$pkg"
```

The user-space package leaves module loading and system authentication settings unchanged. You can uninstall the kernel and user-space packages independently.

## Run the tests

Run one command at a time and check the result before proceeding. The collection script checks that the installed client, reporting script, and library belong to `sil6250-test`. It verifies the installed files with `rpm -V` before running the client. Only `--open` and `--run` request sudo.

### 1. Check the package and device

```bash
./scripts/collect.sh --probe
```

This checks the system environment, installed test package, device node, and driver registration without opening the reader. It verifies the character device numbers, `root:root` ownership, and `0600` permissions. A message that opening the reader requires administrator privileges is expected for a regular user.

If the package is missing, the script saves an environment summary and exits with code `2`. If the module is not loaded, the node appears as `missing`. Stop and investigate `unsafe_node`, `wrong_node`, or `denied`. Proceed only after the probe succeeds.

### 2. Open and close the reader

```bash
./scripts/collect.sh --open
```

Check that the library path is `/usr/libexec/sil6250-test/libfprint-2.so.2` and both `open` and `close` report `ok`. This confirms device access. The next step tests actual fingerprint capture.

### 3. Enroll and verify

The interactive prompts and report are currently in Simplified Chinese. The CSV field names and outcome codes are in English.

| Prompt or report label | Meaning |
|---|---|
| 本次记录保存在 | The session directory follows. |
| 请抬起手指 / 本次未采纳 | Lift your finger / This touch did not count toward enrollment. |
| 使用刚录入的右手食指 | Use your enrolled right index finger. |
| 改用未录入的右手中指 | Switch to your unenrolled right middle finger. |
| 请先抬手，再按回车 | Lift your finger before pressing Enter. Wait one second before touching the reader again. |
| 匹配 / 未匹配 | Match / No match. |
| 警告，出现非预期匹配 | Unexpected match. Check which finger you used. |
| 同指拒识 FRR / 异指误接受 FAR | Same-finger false rejection rate / Different-finger false acceptance rate. |
| 重试 / 错误 / 中断 | Retries / Errors / Aborted attempts. |

Start with three attempts per group in an interactive terminal.

```bash
./scripts/collect.sh --run --trials 3
```

For a full session, run `./scripts/collect.sh --run`. The default is 30 attempts per group. `--trials` accepts 1 to 1,000. A retry during verification uses one attempt. Keep the computer awake throughout the session. **Touch the sensor lightly without pressing the power button.**

1. **Enroll your right index finger.** After each accepted touch or retry, lift your finger completely, wait one second, and touch a slightly different spot. Enrollment takes 15 accepted touches. A retry does not advance the count.
2. **Verify with the same right index finger.** Before each attempt, lift your finger, press Enter, wait one second, then touch the sensor. If it does not respond, lift your finger and wait briefly before trying again.
3. **Switch to your right middle finger.** Confirm you are using the finger you did not enroll, then repeat the same steps. If you see an unexpected match, check whether you used the wrong finger, kept the previous finger on the sensor, or missed a step. Keep the records and run a separate session to investigate. Do not enable login authentication based on this test.
4. **Optional resume check.** Exit the client, suspend and wake the computer, then repeat `--open` and `--run`. This tests reopening the reader after resume. It does not exercise a session held open across suspend.

Press Ctrl+C to cancel. The client requests cancellation after about 15 seconds for opening, 180 seconds for enrollment, 25 seconds per verification, and 15 seconds for closing. The driver may need extra time to finish an I/O operation. Time spent waiting for Enter is excluded.

## Read the results

After accepting the command arguments, the script creates a private directory under `results/` with a UTC timestamp and a random suffix. The directory has mode `0700` and your regular user creates the files with mode `0600`. A failed preflight may leave only the environment summary and a failure message.

| File | Contents |
|---|---|
| `environment.txt` | Kernel version, available module information, package versions, Secure Boot status, and exit code. If the module declares no version, the field may show `unavailable`. Check the `sil6250-dkms` RPM version. |
| `events.csv` | Phase, index, target count, outcome, elapsed time, reason category, and error code. The unprivileged script opens the CSV and redirects the client's standard output to it, so root never needs to open a user-supplied output path. |
| `report.txt` | Enrollment progress, retries, errors, same-finger rejections, different-finger acceptances, and median and 95th-percentile verification times. These timings include waiting for a touch. |

To regenerate the report as your regular user, replace `SESSION` with the actual session directory name.

```bash
python3 -I physical/report.py results/SESSION/events.csv
```

Only `match` and `reject` count toward the denominators of the false rejection rate (FRR) and false acceptance rate (FAR). Failed captures, retries, timeouts, and cancellations are tracked separately. Group labels assume you followed the prompts. The client cannot determine which finger you used.

A small test with another finger cannot establish the overall FAR. Zero false acceptances in that sample do not establish zero risk. The public libfprint API does not expose raw quality scores, feature counts, or match scores, so the report does not estimate them. The collection script does not gather kernel logs, serial numbers, images, or fingerprint templates.

| Exit code | Meaning |
|---|---|
| `0` | The requested step completed. Check the number of valid decisions and any false rejections. |
| `1` | A device operation failed or was interrupted, or an entire group produced no valid decisions. |
| `2` | A preflight, input, or argument check failed. |
| `3` | The session completed with at least one unexpected match in the second group. |

If a later device error or cancellation ends the session early, earlier unexpected results remain in the CSV. The script may return a different status if sudo fails or a signal terminates the process.

## Remove the user-space test package

```bash
sudo dnf remove --no-autoremove sil6250-test
```

Removing the package preserves local test records. See the [kernel module instructions](../packaging/KERNEL.md) to remove the kernel module separately.
