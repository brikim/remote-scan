# Remote Scan

Remote Scan monitors configured directories for filesystem changes and asks Plex or Emby to refresh the affected media library or item. It is intended to run on the system that has direct access to the media, typically in Docker on Linux.

Remote Scan is a C++ application. It uses filesystem watching (for example, inotify on Linux), groups changes for a configured settle period, applies a notification throttle, and sends updates to configured media servers.

> [!NOTE]
> Use a directly mounted/local media filesystem. Network filesystems such as NFS or SMB/Samba may not provide the filesystem events required for reliable monitoring.

## Container usage

The application is started by the container entrypoint and reads `/config/config.conf` by default.

Example Compose configuration:

```yaml
services:
  remote-scan:
    image: brikim/remote-scan:latest
    container_name: remote-scan
    security_opt:
      - no-new-privileges:true
    environment:
      TZ: Etc/UTC
      CONFIG_PATH: /config
      LOG_PATH: /logs
    volumes:
      - /docker/remote-scan/config:/config:ro
      - /docker/remote-scan/logs:/logs
      - /path/to/media:/media:ro
    restart: unless-stopped
```

The example mounts media read-only because Remote Scan only needs to watch and inspect it. The media paths in `config.conf` must use the paths visible inside the container.

## Environment variables

| Variable | Required | Purpose |
| --- | --- | --- |
| `CONFIG_PATH` | Yes | Directory containing `config.conf`. The Docker image defaults this to `/config`. |
| `LOG_PATH` | No | Directory for the file log. The Docker image defaults this to `/logs`. |
| `TZ` | No | Container timezone. |
| `REMOTE_SCAN_TEST_LOGS` | No | Set to any value to enable additional watcher test logs. |

`CONFIG_PATH` and `LOG_PATH` are configured in the Dockerfile, but the application requires `CONFIG_PATH` to contain a readable `config.conf`.

## Configuration

Create `/config/config.conf`. It is JSON, not YAML.

The following example demonstrates the fields used by the current implementation:

```json
{
  "plex": [
    {
      "server_name": "PlexMain",
      "url": "http://plex:32400",
      "api_key": "replace-with-plex-token"
    }
  ],
  "emby": [
    {
      "server_name": "EmbyMain",
      "url": "http://emby:8096",
      "api_key": "replace-with-emby-api-key"
    }
  ],
  "apprise_logging": {
    "enabled": false,
    "url": "",
    "key": "",
    "message_title": "Remote Scan"
  },
  "gotify_logging": {
    "enabled": false,
    "url": "",
    "key": "",
    "message_title": "Remote Scan",
    "priority": 5
  },
  "remote_scan": {
    "dry_run": false,
    "seconds_before_notify": 90,
    "seconds_between_notifies": 15,
    "scans": [
      {
        "name": "Movies",
        "base_path": "/media",
        "paths_from_base": [
          { "path": "Movies" },
          { "path": "MovieImports" }
        ],
        "plex": [
          {
            "server_name": "PlexMain",
            "library": "Movies",
            "media_path": "/media"
          }
        ],
        "emby": [
          {
            "server_name": "EmbyMain",
            "library": "Movies",
            "media_path": "/media"
          }
        ],
        "jellyfin": []
      }
    ],
    "ignore_folders": [
      { "ignore_folder": "@eaDir" }
    ],
    "valid_file_extensions": [
      { "extension": "mkv" },
      { "extension": "mp4" },
      { "extension": "nfo" }
    ],
    "image_extensions": [
      { "extension": "jpg" },
      { "extension": "jpeg" },
      { "extension": "png" }
    ]
  }
}
```

### Top-level servers

| Field | Purpose |
| --- | --- |
| `plex` | Named Plex servers. |
| `emby` | Named Emby servers. |
| `apprise_logging` | Optional Apprise logging integration. |
| `gotify_logging` | Optional Gotify logging integration. |
| `remote_scan` | Watch and notification settings. |

A server name is used to reference that server from a scan.

### Server entries

```json
{
  "server_name": "PlexMain",
  "url": "http://plex:32400",
  "api_key": "token"
}
```

- `server_name`: unique name referenced by scans.
- `url`: server base URL, including the port if required.
- `api_key`: authentication token/API key.

The configuration reader may contain Jellyfin fields, but Jellyfin notifications are not currently implemented. Jellyfin entries should not be used as a functioning notification target.

### Remote Scan settings

| Field | Purpose | Default |
| --- | --- | --- |
| `dry_run` | Logs notifications without sending media-server refresh requests. | `false` |
| `seconds_before_notify` | Settle time after the last relevant change before processing it. | `90` |
| `seconds_between_notifies` | Minimum interval enforced between monitor notifications. | `15` |
| `scans` | One or more sets of watched paths and destinations. | required |
| `ignore_folders` | Path components that should be ignored. | optional |
| `valid_file_extensions` | File extensions that count as media changes. Empty means no extension allow-list. | optional |
| `image_extensions` | Extensions treated as images for Emby refresh behavior. | optional |

Use JSON booleans (`true`/`false`) and JSON numbers. Quoted values such as `"True"` or `"30"` are not the intended types.

### Scan entries

Each scan has:

| Field | Purpose |
| --- | --- |
| `name` | Unique name used to associate filesystem events with notification configuration. |
| `base_path` | Container-visible base path. |
| `paths_from_base` | Relative paths beneath `base_path` to watch. |
| `plex` | Plex libraries to notify. Optional. |
| `emby` | Emby libraries to notify. Optional. |

Example watched path:

```json
{
  "base_path": "/media",
  "paths_from_base": [
    { "path": "Movies" }
  ]
}
```

Each watched relative path must resolve to an existing directory. Paths that do not exist when startup completes are not watched.

### Library entries

Plex and Emby scan entries use:

```json
{
  "server_name": "PlexMain",
  "library": "Movies",
  "media_path": "/media"
}
```

- `server_name`: name from the corresponding top-level server list.
- `library`: media-server library name or identifier, depending on the integration's lookup behavior.
- `media_path`: container/media host path mapping used to translate watched paths for the media server.

The exact `media_path` replacement is integration-specific. Configuring the path visible in Remote Scan and the corresponding server-visible path correctly is important.

### Ignore folders

```json
"ignore_folders": [
  { "ignore_folder": "@eaDir" }
]
```

An ignore entry is matched against path components. Choose names carefully; broad names can suppress unrelated directories.

### Logging

File logging is enabled when `LOG_PATH` is set. Additional Apprise or Gotify destinations can be enabled in the configuration.

Apprise:

| Field | Purpose |
| --- | --- |
| `enabled` | Enable Apprise logging. |
| `url` | Apprise destination URL. |
| `key` | Destination/configuration key. |
| `message_title` | Notification title. |

Gotify:

| Field | Purpose |
| --- | --- |
| `enabled` | Enable Gotify logging. |
| `url` | Gotify destination URL. |
| `key` | Gotify application token. |
| `message_title` | Notification title. |
| `priority` | Gotify priority. |

## Notification behavior

On relevant create, modify, rename, or delete events, Remote Scan adds or updates an in-memory monitor entry. It waits for the configured settle period and notification throttle before notifying media servers.

- **Plex:** the integration identifies a library and requests a scan of optimized affected paths.
- **Emby:** directory changes or image-file changes may request a full library scan; other file changes can be sent as media updates.
- **Dry run:** notification calls are skipped, while the relevant behavior can still be logged.

The application has no config reload/restart-on-change behavior documented or implemented; restart the container after changing `config.conf`.

## Current limitations

- Jellyfin configuration and documentation exist, but Jellyfin notification is not implemented.
- Configuration is read at startup.
- Unknown JSON keys are ignored.
- Application-level semantic validation is limited.
- The container is not a complete operator diagnostic environment.
- Network-mounted filesystems may not emit reliable filesystem events.

## Troubleshooting

- **Application exits with “Config file not valid”:** verify that `/config/config.conf` exists and is valid JSON.
- **No directories are watched:** verify `base_path / paths_from_base` resolves to existing paths inside the container.
- **No media-server notification:** verify server names, URLs/API keys, library names, and `media_path`.
- **Notifications happen too slowly:** review `seconds_before_notify` and `seconds_between_notifies`.
- **Filesystem changes are missed:** verify direct local mounts and container read access.
- **Dry-run behavior:** set `dry_run: false` before expecting refresh requests.
