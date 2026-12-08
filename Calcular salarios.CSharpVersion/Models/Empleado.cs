namespace Calcular_salarios.CSharpVersion.Models;

public sealed record Empleado
{
    public string? Id { get; init; }
    public required string Nombre { get; init; }
    public decimal SalarioBase { get; init; }
    public decimal Descuento { get; init; }

    public decimal SalarioNeto => SalarioBase - SalarioBase * Descuento / 100m;
}
