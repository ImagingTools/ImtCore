# Contributing to ImtCore

Thank you for your interest in contributing to ImtCore. This page describes
what is needed before a pull request can be merged.

## Contributor License Agreement

ImtCore is developed and published by ImagingTools GmbH under the
[GNU Lesser General Public License 2.1](LICENSE). ImagingTools GmbH also uses
ImtCore in its own products and under other license terms. It can only
accept contributions if a signed Contributor License Agreement (CLA) is on
file for the author. You keep the copyright in your work; the CLA grants
ImagingTools GmbH the rights it needs to distribute it.

Every pull request gets the status check **CLA**:

- Members of the ImagingTools organization pass automatically.
- For all other accounts, the check fails until a signed agreement has been
  received and the GitHub account is listed in
  [`.github/cla/signed.txt`](.github/cla/signed.txt).

A pull request cannot be merged while this check fails.

### Which agreement do I sign?

| You contribute ... | Sign |
|---|---|
| as a private person, and nobody else holds rights in your work | [Individual CLA](.github/cla/individual-cla.md) |
| as part of your job, or your employer or a client holds rights in your work | [Corporate CLA](.github/cla/corporate-cla.md), signed by your employer and listing you in Schedule A, **and** the [Individual CLA](.github/cla/individual-cla.md) |

In many countries, including Germany, the rights in software written in the
course of employment belong to the employer. If in doubt, ask your employer
before you sign.

### How to sign

1. Download or print the agreement, fill in all fields including your
   GitHub account, and sign it by hand or with a qualified electronic
   signature.
2. Send the signed agreement as a PDF to **[E-MAIL, e.g. info@imagingtools.de]**
   with the subject line `CLA – <your GitHub account>`.
3. ImagingTools GmbH adds your GitHub account to `.github/cla/signed.txt`.
   The CLA check of your open pull requests is then repeated automatically.

You only need to sign once. The agreement covers all your past and future
contributions to projects of ImagingTools GmbH.

## Pull requests

- Base your work on the `main` branch and keep each pull request focused on
  one change.
- The builds for Windows and Linux must pass.
- At least one approving review is required.
- Pull requests are merged through the merge queue.

## Security issues

Please do not report security vulnerabilities in public issues. See
[SECURITY.md](SECURITY.md).
