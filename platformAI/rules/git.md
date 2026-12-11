# Git and worktree safety

- Inspect branch and status before editing. Preserve existing staged, unstaged and untracked work.
- Do not switch branches, create commits, push, reset, amend or discard edits
  unless requested. Avoid broad staging that includes credentials or local artifacts.
- Keep firmware changes separate from AI guidance when preparing commits.
- Do not edit generated output or vendored sources unless explicitly in scope;
  fix the owning source or generator instead.
- Before authorized deletion, resolve and verify the exact target stays inside
  the intended workspace. Never treat cleanup as permission to erase user data.
