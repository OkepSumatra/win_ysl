/* jalan.exe: menggantikan oobe\windeploy.exe di lapisan uji emulator, menjalankan C:\ysl\uji\uji.cmd sebagai SYSTEM */
#include <windows.h>
void Mulai (void) {
  STARTUPINFOW S = { .cb = sizeof S }; PROCESS_INFORMATION P; WCHAR C[] = L"cmd.exe /c C:\\ysl\\uji\\uji.cmd";
  if (CreateProcessW (NULL, C, NULL, NULL, FALSE, 0, NULL, L"C:\\ysl\\uji", &S, &P)) WaitForSingleObject (P.hProcess, INFINITE);
  Sleep (INFINITE);
}
