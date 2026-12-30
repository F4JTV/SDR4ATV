; SDR4ATV installer (Inno Setup 6.3 or later), made by build_windows.bat:
;   ISCC /DMyAppVersion=0.9.0 /DSourceDir=<dist\SDR4ATV> sdr4atv.iss

#ifndef MyAppVersion
  #define MyAppVersion "0.9.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\SDR4ATV"
#endif

[Setup]
AppId={{88EABC38-D701-4691-A929-DD43B3E7CB65}
AppName=SDR4ATV
AppVersion={#MyAppVersion}
AppVerName=SDR4ATV {#MyAppVersion}
AppPublisher=SDR4ATV
AppComments=Amateur television (DATV and ATV) receiver and transmitter
DefaultDirName={autopf}\SDR4ATV
DefaultGroupName=SDR4ATV
DisableProgramGroupPage=yes
LicenseFile=..\..\LICENSE
OutputBaseFilename=SDR4ATV-{#MyAppVersion}-win64-setup
SetupIconFile=..\..\assets\sdr4atv.ico
UninstallDisplayIcon={app}\sdr4atv.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
MinVersion=10.0

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "french"; MessagesFile: "compiler:Languages\French.isl"

[CustomMessages]
english.DriversGroup=Drivers of the radios:
french.DriversGroup=Pilotes des radios :
english.DriverRtl=RTL-SDR, Fobos SDR: set up WinUSB, the driver of Windows, as Zadig does
french.DriverRtl=RTL-SDR, Fobos SDR : mettre en place WinUSB, le pilote de Windows, comme le fait Zadig
english.DriverPluto=ADALM-Pluto, Pluto+ on USB: download and install the drivers of Analog Devices
french.DriverPluto=ADALM-Pluto, Pluto+ en USB : télécharger et installer les pilotes d'Analog Devices
english.DriverSdrplay=SDRplay RSP: open the page of its API at the end, to download it
french.DriverSdrplay=SDRplay RSP : ouvrir à la fin la page de son API, pour la télécharger
english.DriverBladerf=bladeRF: open the page of the software of Nuand at the end, to download it
french.DriverBladerf=bladeRF : ouvrir à la fin la page du logiciel de Nuand, pour le télécharger
english.DownloadTitle=Drivers of the Pluto
french.DownloadTitle=Pilotes du Pluto
english.DownloadText=Setup downloads the drivers from the page of Analog Devices on GitHub.
french.DownloadText=L'installation télécharge les pilotes depuis la page d'Analog Devices sur GitHub.
english.DownloadFailed=The drivers of the Pluto could not be downloaded; the rest is installed all the same.%n%n%1
french.DownloadFailed=Les pilotes du Pluto n'ont pas pu être téléchargés ; le reste est installé quand même.%n%n%1
english.RtlStatus=Setting up the driver of the RTL-SDR...
french.RtlStatus=Mise en place du pilote du RTL-SDR...
english.PlutoStatus=Installing the drivers of the Pluto...
french.PlutoStatus=Installation des pilotes du Pluto...
english.RtlFailed=The driver of the RTL-SDR could not be set up. SDR4ATV is installed all the same; Zadig (zadig.akeo.ie) can do it as well.%n%nDetails: %1
french.RtlFailed=Le pilote du RTL-SDR n'a pas pu être mis en place. SDR4ATV est installé quand même ; Zadig (zadig.akeo.ie) peut aussi le faire.%n%nDétails : %1
english.RtlReplug=The driver of the RTL-SDR is set up: unplug the receiver and plug it in again before using it.
french.RtlReplug=Le pilote du RTL-SDR est en place : débranchez le récepteur et rebranchez-le avant de l'utiliser.
english.PlutoFailed=The drivers of the Pluto were not installed.
french.PlutoFailed=Les pilotes du Pluto n'ont pas été installés.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "rtlsdr"; Description: "{cm:DriverRtl}"; GroupDescription: "{cm:DriversGroup}"
Name: "pluto"; Description: "{cm:DriverPluto}"; GroupDescription: "{cm:DriversGroup}"; Flags: unchecked
; The API of SDRplay may only be downloaded from its own site
Name: "sdrplay"; Description: "{cm:DriverSdrplay}"; GroupDescription: "{cm:DriversGroup}"; Flags: unchecked; Check: SdrplayMissing
; It has the drivers, the library and the FPGA images
Name: "bladerf"; Description: "{cm:DriverBladerf}"; GroupDescription: "{cm:DriversGroup}"; Flags: unchecked; Check: BladerfMissing

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\SDR4ATV"; Filename: "{app}\sdr4atv.exe"
Name: "{autodesktop}\SDR4ATV"; Filename: "{app}\sdr4atv.exe"; Tasks: desktopicon

[Run]
Filename: "https://sdrplay.com/hardware-api/"; Flags: shellexec nowait runasoriginaluser skipifsilent; Tasks: sdrplay
Filename: "https://www.nuand.com/win_installers/"; Flags: shellexec nowait runasoriginaluser skipifsilent; Tasks: bladerf
Filename: "{app}\sdr4atv.exe"; Description: "{cm:LaunchProgram,SDR4ATV}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: files; Name: "{commonappdata}\SDR4ATV\drivers.log"
Type: dirifempty; Name: "{commonappdata}\SDR4ATV"

[Code]
const
  // https://github.com/analogdevicesinc/plutosdr-m2k-drivers-win, version 0.9
  PlutoUrl = 'https://github.com/analogdevicesinc/plutosdr-m2k-drivers-win/releases/download/v0.9/PlutoSDR-M2k-USB-Drivers.exe';
  PlutoSha256 = 'c53dac79be6af8e268b2b5460856d46501f3a61c7b820cbfc3fe24288960550d';

var
  DownloadPage: TDownloadWizardPage;
  PlutoReady: Boolean;

function SdrplayMissing: Boolean;
begin
  Result := not RegKeyExists(HKLM64, 'SOFTWARE\SDRplay\Service\API') and
            not RegKeyExists(HKLM32, 'SOFTWARE\SDRplay\Service\API');
end;

function BladerfMissing: Boolean;
begin
  Result := not RegKeyExists(HKLM64, 'SOFTWARE\Nuand LLC') and not RegKeyExists(HKLM32, 'SOFTWARE\Nuand LLC');
end;

procedure InitializeWizard;
begin
  DownloadPage := CreateDownloadPage(CustomMessage('DownloadTitle'), CustomMessage('DownloadText'), nil);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID <> wpReady) or not WizardIsTaskSelected('pluto') then
    Exit;
  DownloadPage.Clear;
  DownloadPage.Add(PlutoUrl, 'pluto-drivers.exe', PlutoSha256);
  DownloadPage.Show;
  try
    try
      DownloadPage.Download;
      PlutoReady := True;
    except
      if not DownloadPage.AbortedByUser then
        SuppressibleMsgBox(FmtMessage(CustomMessage('DownloadFailed'), [GetExceptionMessage]), mbError, MB_OK, IDOK);
    end;
  finally
    DownloadPage.Hide;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Code: Integer;
begin
  if CurStep <> ssPostInstall then
    Exit;
  if WizardIsTaskSelected('rtlsdr') then begin
    WizardForm.StatusLabel.Caption := CustomMessage('RtlStatus');
    // asks for the administrator rights by itself when Setup does not have them
    if not Exec(ExpandConstant('{app}\sdr4atv-drivers.exe'), '/quiet', '', SW_SHOWNORMAL, ewWaitUntilTerminated, Code) then
      Code := 2;
    if Code = 3010 then
      SuppressibleMsgBox(CustomMessage('RtlReplug'), mbInformation, MB_OK, IDOK)
    else if Code <> 0 then
      SuppressibleMsgBox(FmtMessage(CustomMessage('RtlFailed'), [ExpandConstant('{commonappdata}\SDR4ATV\drivers.log')]),
                         mbError, MB_OK, IDOK);
  end;
  if PlutoReady then begin
    WizardForm.StatusLabel.Caption := CustomMessage('PlutoStatus');
    if not ShellExec('', ExpandConstant('{tmp}\pluto-drivers.exe'), '/SILENT /NORESTART', '', SW_SHOWNORMAL,
                     ewWaitUntilTerminated, Code) or (Code <> 0) then
      SuppressibleMsgBox(CustomMessage('PlutoFailed'), mbError, MB_OK, IDOK);
  end;
end;
