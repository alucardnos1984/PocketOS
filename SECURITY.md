# Security Policy

## Supported versions

PocketOS is under active development. No stable, security-supported release has been established. Development branches and experimental firmware should not be treated as production-ready.

## Reporting a vulnerability

Please report suspected vulnerabilities privately through the repository's [Security tab](https://github.com/alucardnos1984/PocketOS/security) using **Report a vulnerability**, if available. If private reporting is not enabled, open a general issue requesting a private reporting channel without including sensitive technical details.

Include the affected revision or firmware version, hardware configuration, a description of the impact, and safe reproduction steps. Remove credentials, tokens, private network information and personal data from logs.

Please allow maintainers an opportunity to investigate before publishing exploit details. No fixed response or remediation timeline is currently guaranteed.

## Security scope

Relevant areas include firmware and OTA integrity, dynamic module loading, application compatibility, storage and data handling, authentication, TLS certificate validation, wireless services and the management interface.

Use wireless tools only on devices and networks you own or are authorized to test. Do not test against unrelated third parties.

## Experimental firmware

Back up factory firmware before installing experimental builds. Do not assume that inherited upstream security behavior or hardware support has been validated on PocketOS. Install applications and firmware only from sources you trust.

For vulnerabilities specific to the original AmoledOS project, coordinate with its upstream maintainers where appropriate.
