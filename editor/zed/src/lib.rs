use zed_extension_api::{self as zed, settings::LspSettings, LanguageServerId, Result};

const SERVER: &str = "zysu-lsp";

struct ZysuExtension;

impl zed::Extension for ZysuExtension {
    fn new() -> Self {
        ZysuExtension
    }

    fn language_server_command(
        &mut self,
        _id: &LanguageServerId,
        worktree: &zed::Worktree,
    ) -> Result<zed::Command> {
        let configured = LspSettings::for_worktree(SERVER, worktree)
            .ok()
            .and_then(|settings| settings.binary);
        let arguments = configured
            .as_ref()
            .and_then(|binary| binary.arguments.clone())
            .unwrap_or_default();
        let command = configured
            .and_then(|binary| binary.path)
            .or_else(|| worktree.which(SERVER))
            .or_else(|| {
                let local = format!("{}/build/{}", worktree.root_path(), SERVER);
                Some(local)
            })
            .ok_or_else(|| format!("nao encontrei o {SERVER}"))?;
        Ok(zed::Command {
            command,
            args: arguments,
            env: Default::default(),
        })
    }
}

zed::register_extension!(ZysuExtension);
