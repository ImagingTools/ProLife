# SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
<#
.SYNOPSIS
    Dot-sourced by the CI runners of the API suites: authorizes at Puma the ProLife
    server that registered itself there. Without its token Puma refuses every request of ProLife.
#>

function Invoke-ProductGql([string]$ProductId, [int]$Port, [string]$Query, [string]$Token) {
    $headers = @{ productid = $ProductId }
    if ($Token) { $headers['x-authentication-token'] = $Token }
    $body = [Text.Encoding]::UTF8.GetBytes((@{ query = $Query } | ConvertTo-Json -Compress))
    return Invoke-RestMethod -Uri "http://localhost:$Port/$ProductId/graphql" -Method Post -Headers $headers -ContentType 'application/json; charset=utf-8' -Body $body
}

# A receiver authorizes the servers of products to its superuser
function Get-SuperuserToken([string]$ProductId, [int]$Port) {
    $environmentFile = Join-Path $PSScriptRoot 'ProLifeApi-Dev.postman_environment.json'
    $suPassword = (Get-Content $environmentFile -Raw | ConvertFrom-Json).values | Where-Object { $_.key -eq 'suPassword' } | Select-Object -ExpandProperty value
    # A JSON string literal is a valid GraphQL one: quotes and backslashes in the password stay escaped
    $passwordLiteral = ConvertTo-Json ([string]$suPassword) -Compress
    $response = Invoke-ProductGql $ProductId $Port "query Authorization { Authorization(input: { login: `"su`", password: $passwordLiteral, productId: `"$ProductId`" }) { token } }" ''
    $suToken = $response.data.Authorization.token
    if (-not $suToken) { throw "Unable to log in to $ProductId to authorize the servers of products" }
    return $suToken
}

<#
    The servers of a product register themselves at the receiver and wait. The run authorizes them with every
    permission the receiver offers (the suite exercises everything the products do) and waits until a server that is
    asking now (its last request changes) has got its token. The test server asks every second.
#>
function Grant-ServerAccess([string]$ReceiverProductId, [int]$Port, [string]$ClientProductId, [int]$TimeoutSeconds = 60) {
    Write-Host "`n=== Authorizing the $ClientProductId server at $ReceiverProductId ===" -ForegroundColor Cyan
    $suToken = Get-SuperuserToken $ReceiverProductId $Port

    $response = Invoke-ProductGql $ReceiverProductId $Port "query GetServerTokenReceiver { GetServerTokenReceiver { groups { entries { permissionId } } } }" $suToken
    $scopeList = (@($response.data.GetServerTokenReceiver.groups | ForEach-Object { $_.entries } | ForEach-Object { "`"$($_.permissionId)`"" })) -join ', '

    $firstSeen = @{}
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while ($true) {
        $response = Invoke-ProductGql $ReceiverProductId $Port "query GetServerInstanceList { GetServerInstanceList(input: { clientProductId: `"$ClientProductId`" }) { instances { id productId instanceName status lastSeenAt tokenCreatedAt } } }" $suToken
        if ($response.errors) {
            throw "Unable to list the servers registered at ${ReceiverProductId}: $($response.errors | ConvertTo-Json -Depth 4 -Compress)"
        }
        $instances = @($response.data.GetServerInstanceList.instances | Where-Object { $_.productId -eq $ClientProductId })

        foreach ($instance in @($instances | Where-Object { $_.status -ne 'Authorized' })) {
            $result = Invoke-ProductGql $ReceiverProductId $Port "mutation AuthorizeServerInstance { AuthorizeServerInstance(input: { id: `"$($instance.id)`", scopes: [$scopeList] }) { success } }" $suToken
            if (-not $result.data.AuthorizeServerInstance.success) {
                throw "Unable to authorize the $ClientProductId server '$($instance.instanceName)' at ${ReceiverProductId}: $($result.errors | ConvertTo-Json -Depth 4 -Compress)"
            }
            Write-Host "Authorized the $ClientProductId server '$($instance.instanceName)'"
        }

        $isServed = $false
        foreach ($instance in $instances) {
            $lastSeenAt = [string]$instance.lastSeenAt
            if (-not $firstSeen.ContainsKey($instance.id)) {
                $firstSeen[$instance.id] = $lastSeenAt
            }
            elseif ($firstSeen[$instance.id] -ne $lastSeenAt -and $instance.status -eq 'Authorized' -and $instance.tokenCreatedAt) {
                $isServed = $true
            }
        }
        if ($isServed) {
            # The token reaches the server in the answer to its request: give it the moment to take it
            Start-Sleep -Seconds 1
            return
        }

        if ((Get-Date) -gt $deadline) {
            throw "No $ClientProductId server got its token at $ReceiverProductId within $TimeoutSeconds seconds"
        }
        Start-Sleep -Milliseconds 1500
    }
}
