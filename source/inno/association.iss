{ A private per-user project ProgID. Never rewrite vendor ProgIDs or
  Windows UserChoice. Isolated test builds use a private HKCU subtree. }
function AssociationBase: String;
begin
  #ifdef TestMode
  Result := TestRegistryBase + '\Classes\';
  #else
  Result := 'Software\Classes\';
  #endif
end;

function AssociationId: String;
begin
  Result := 'NotchChinese.Project';
end;

function AssociationCommand: String;
begin
  Result := '"' + InstallRoot + '\NotchChineseLauncher.exe" --host "' + ExpandConstant('{app}') + '" -- "%1"';
end;

function AssociationIcon: String;
begin
  Result := '"' + ExpandConstant('{app}') + '\Notch.exe",0';
end;

function AssociationValueAvailable(Key, Name, Expected: String): Boolean;
var
  Current: String;
begin
  if not RegValueExists(HKCU, Key, Name) then Result := True
  else Result := RegQueryStringValue(HKCU, Key, Name, Current) and (Current = Expected);
end;

function ValidateFileAssociation: String;
var
  Current, ProgIdKey: String;
begin
  Result := '';
  if not WizardIsTaskSelected('fileassoc') then Exit;
  ProgIdKey := AssociationBase + AssociationId;
  if (GetIniString('FileAssociation', 'Managed', '', StateFile) <> '1') and
     RegKeyExists(HKCU, ProgIdKey) then begin
    Result := '已有未归属的中文工程关联，未覆盖现有设置。';
    Exit;
  end;
  if not AssociationValueAvailable(ProgIdKey + '\shell\open\command', '', AssociationCommand) or
     not AssociationValueAvailable(ProgIdKey + '\DefaultIcon', '', AssociationIcon) or
     not AssociationValueAvailable(ProgIdKey + '\Application', 'ApplicationName', 'Notch 中文版') or
     not AssociationValueAvailable(ProgIdKey, '', 'Notch 工程') then begin
    Result := '中文工程关联已被修改，未覆盖现有设置。';
    Exit;
  end;
  if RegValueExists(HKCU, AssociationBase + '.dfx', '') and
     not RegQueryStringValue(HKCU, AssociationBase + '.dfx', '', Current) then
    Result := '.dfx 关联格式异常，未修改原设置。';
end;

function EnsureOpenWith: Boolean;
begin
  { The presence of this value is sufficient. Its data and registry type may
    belong to the user; never replace an existing OpenWith entry. }
  if RegValueExists(HKCU, AssociationBase + '.dfx\OpenWithProgids', AssociationId) then
    Result := True
  else
    Result := RegWriteStringValue(HKCU, AssociationBase + '.dfx\OpenWithProgids', AssociationId, '');
end;

procedure RestoreFileAssociation;
var
  Base, Current, Previous, Command, Icon: String;
begin
  if GetIniString('FileAssociation', 'Managed', '', StateFile) <> '1' then Exit;
  #ifdef TestMode
  if ExpandConstant('{param:TESTASSOCRESTOREFAIL|0}') = '1' then
    RaiseException('Isolated association restore failure');
  #endif
  Base := AssociationBase;
  if RegQueryStringValue(HKCU, Base + '.dfx', '', Current) and
     (Current = AssociationId) then begin
    Previous := GetIniString('FileAssociation', 'Previous', '', StateFile);
    if GetIniString('FileAssociation', 'HadDefault', '0', StateFile) = '1' then begin
      if not RegWriteStringValue(HKCU, Base + '.dfx', '', Previous) then
        RaiseException('无法恢复 .dfx 原有文件关联。');
    end else begin
      if not RegDeleteValue(HKCU, Base + '.dfx', '') then
        RaiseException('无法移除 .dfx 中文启动关联。');
      RegDeleteKeyIfEmpty(HKCU, Base + '.dfx');
    end;
  end;
  if (GetIniString('FileAssociation', 'HadOpenWith', '1', StateFile) = '0') and
     RegQueryStringValue(HKCU, Base + '.dfx\OpenWithProgids', AssociationId, Current) and
     (Current = '') then begin
    if not RegDeleteValue(HKCU, Base + '.dfx\OpenWithProgids', AssociationId) then
      RaiseException('无法清理工程的打开方式。');
    RegDeleteKeyIfEmpty(HKCU, Base + '.dfx\OpenWithProgids');
    RegDeleteKeyIfEmpty(HKCU, Base + '.dfx');
  end;
  if RegQueryStringValue(HKCU, Base + AssociationId + '\Application', 'ApplicationName', Current) and
     (Current = 'Notch 中文版') then begin
    if not RegDeleteValue(HKCU, Base + AssociationId + '\Application', 'ApplicationName') then
      RaiseException('无法清理中文启动器的应用名称。');
    RegDeleteKeyIfEmpty(HKCU, Base + AssociationId + '\Application');
  end;
  { Remove only values written by this installer. Users may add a custom verb
    or other value below our ProgID after installation. }
  if RegQueryStringValue(HKCU, Base + AssociationId + '\shell\open\command', '', Command) and
     (Command = AssociationCommand) then begin
    if not RegDeleteValue(HKCU, Base + AssociationId + '\shell\open\command', '') then
      RaiseException('无法清理中文启动器的打开命令。');
    RegDeleteKeyIfEmpty(HKCU, Base + AssociationId + '\shell\open\command');
    RegDeleteKeyIfEmpty(HKCU, Base + AssociationId + '\shell\open');
    RegDeleteKeyIfEmpty(HKCU, Base + AssociationId + '\shell');
  end;
  { These writes precede the open command during installation. A failed later
    write must still clean each matching value, while preserving user values. }
  if RegQueryStringValue(HKCU, Base + AssociationId + '\DefaultIcon', '', Icon) and
     (Icon = AssociationIcon) then begin
    if not RegDeleteValue(HKCU, Base + AssociationId + '\DefaultIcon', '') then
      RaiseException('无法清理中文启动器的文件图标。');
    RegDeleteKeyIfEmpty(HKCU, Base + AssociationId + '\DefaultIcon');
  end;
  if RegQueryStringValue(HKCU, Base + AssociationId, '', Current) and
     (Current = 'Notch 工程') then
    if not RegDeleteValue(HKCU, Base + AssociationId, '') then
      RaiseException('无法清理中文启动器的文件类型名称。');
  RegDeleteKeyIfEmpty(HKCU, Base + AssociationId);
  DeleteIniSection('FileAssociation', StateFile);
end;

procedure InstallFileAssociation;
var
  Base, Current, HadDefault, HadOpenWith, Error: String;
begin
  if not WizardIsTaskSelected('fileassoc') then begin
    RestoreFileAssociation;
    Exit;
  end;
  Base := AssociationBase;
  Error := ValidateFileAssociation;
  if Error <> '' then RaiseException(Error);
  Current := '';
  HadDefault := '0';
  if RegValueExists(HKCU, Base + '.dfx', '') then begin
    if not RegQueryStringValue(HKCU, Base + '.dfx', '', Current) then
      RaiseException('.dfx 关联格式异常，未修改原设置。');
    HadDefault := '1';
  end;
  { Keep the original backup across upgrades. }
  if (GetIniString('FileAssociation', 'Managed', '', StateFile) <> '1') or
     (Current <> AssociationId) then begin
    HadOpenWith := GetIniString('FileAssociation', 'HadOpenWith', '0', StateFile);
    if GetIniString('FileAssociation', 'Managed', '', StateFile) <> '1' then begin
      HadOpenWith := '0';
      if RegValueExists(HKCU, Base + '.dfx\OpenWithProgids', AssociationId) then
        HadOpenWith := '1';
    end;
    if not SetIniString('FileAssociation', 'Previous', Current, StateFile) or
       not SetIniString('FileAssociation', 'HadDefault', HadDefault, StateFile) or
       not SetIniString('FileAssociation', 'HadOpenWith', HadOpenWith, StateFile) or
       not SetIniString('FileAssociation', 'Managed', '1', StateFile) then
      RaiseException('无法备份原文件关联，未修改原设置。');
  end;
  try
    if not RegWriteStringValue(HKCU, Base + AssociationId, '', 'Notch 工程') or
       not RegWriteStringValue(HKCU, Base + AssociationId + '\Application', 'ApplicationName', 'Notch 中文版') or
       not RegWriteStringValue(HKCU, Base + AssociationId + '\DefaultIcon', '', AssociationIcon) or
       not RegWriteStringValue(HKCU, Base + AssociationId + '\shell\open\command', '', AssociationCommand) or
       not EnsureOpenWith or
       not RegWriteStringValue(HKCU, Base + '.dfx', '', AssociationId) then
      RaiseException('无法注册 .dfx 中文启动关联。');
  except
    RestoreFileAssociation;
    RaiseException('文件关联设置失败，已尝试恢复原设置；请查看安装日志。');
  end;
end;
