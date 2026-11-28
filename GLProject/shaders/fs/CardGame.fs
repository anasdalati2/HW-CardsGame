#version 460 core
out vec4 FragColor;

struct DirLight {
    vec3 direction;
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
};

struct PointLight {
    vec3 position;
    float constant;
    float linear;
    float quadratic;
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
};

struct SpotLight {
    vec3 position;
    vec3 direction;
    float cutOff;
    float outerCutOff;
    float constant;
    float linear;
    float quadratic;
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
};

struct Material {
    float shininess;
    float specularStrength;
    vec3 emissive;
};

#define NR_POINT_LIGHTS 3

in vec3 fragPos;
in vec3 fragNormal;
in vec2 texCoord;
in vec4 fragPosLightSpace;

uniform vec3 objectColor;
uniform sampler2D texture_diffuse1;
uniform sampler2D shadowMap;
uniform bool useShadows;

uniform Material material;
uniform vec3 viewPos;
uniform DirLight dirLight;
uniform PointLight pointLights[NR_POINT_LIGHTS];
uniform SpotLight spotLight;

uniform bool roundedCard;
uniform vec2 cardImageSize;
uniform vec2 cardInset;
uniform float cardRadius;

float ShadowFactor(vec3 normal, vec3 lightDir)
{
    vec3 p = fragPosLightSpace.xyz / fragPosLightSpace.w;
    p = p * 0.5 + 0.5;
    if (p.z > 1.0 || p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0)
        return 0.0;

    float bias = max(0.0006 * (1.0 - dot(normal, lightDir)), 0.00012);

    float shadow = 0.0;
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y) {
            float closest = texture(shadowMap, p.xy + vec2(x, y) * texel).r;
            shadow += (p.z - bias > closest) ? 1.0 : 0.0;
        }
    return shadow / 9.0;
}

vec3 Specular(vec3 lightSpec, vec3 normal, vec3 lightDir, vec3 viewDir)
{
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(normal, halfwayDir), 0.0), material.shininess);
    return lightSpec * spec * material.specularStrength;
}

vec3 CalcDirLight(DirLight light, vec3 normal, vec3 viewDir, vec3 color)
{
    vec3 lightDir = normalize(-light.direction);
    float diff = max(dot(normal, lightDir), 0.0);
    return light.ambient * color + light.diffuse * diff * color + Specular(light.specular, normal, lightDir, viewDir);
}

vec3 CalcPointLight(PointLight light, vec3 normal, vec3 viewDir, vec3 color)
{
    vec3 lightDir = normalize(light.position - fragPos);
    float diff = max(dot(normal, lightDir), 0.0);
    float distance = length(light.position - fragPos);
    float attenuation = 1.0 / (light.constant + light.linear * distance + light.quadratic * distance * distance);
    vec3 result = light.ambient * color + light.diffuse * diff * color + Specular(light.specular, normal, lightDir, viewDir);
    return result * attenuation;
}

vec3 CalcSpotLight(SpotLight light, vec3 normal, vec3 viewDir, vec3 color)
{
    vec3 lightDir = normalize(light.position - fragPos);
    float diff = max(dot(normal, lightDir), 0.0);
    float distance = length(light.position - fragPos);
    float attenuation = 1.0 / (light.constant + light.linear * distance + light.quadratic * distance * distance);
    float theta = dot(lightDir, normalize(-light.direction));
    float epsilon = light.cutOff - light.outerCutOff;
    float intensity = clamp((theta - light.outerCutOff) / epsilon, 0.0, 1.0);

    float shadow = useShadows ? ShadowFactor(normal, lightDir) : 0.0;

    vec3 ambient = light.ambient * color;
    vec3 diffuse = light.diffuse * diff * color;
    vec3 specular = Specular(light.specular, normal, lightDir, viewDir);
    return (ambient + (1.0 - shadow) * (diffuse + specular)) * attenuation * intensity;
}

void main()
{
    if (roundedCard) {
        vec2 px = texCoord * cardImageSize;
        vec2 halfSize = cardImageSize * 0.5 - cardInset;
        vec2 q = abs(px - cardImageSize * 0.5) - (halfSize - vec2(cardRadius));
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - cardRadius;
        if (d > 0.0) discard;
    }

    vec4 texel = texture(texture_diffuse1, texCoord);
    vec3 color = texel.rgb * objectColor;

    vec3 norm;
    if (dot(fragNormal, fragNormal) > 1e-6)
        norm = normalize(fragNormal);
    else
        norm = normalize(cross(dFdx(fragPos), dFdy(fragPos)));
    vec3 viewDir = normalize(viewPos - fragPos);

    vec3 result = CalcDirLight(dirLight, norm, viewDir, color);
    for (int i = 0; i < NR_POINT_LIGHTS; i++)
        result += CalcPointLight(pointLights[i], norm, viewDir, color);
    result += CalcSpotLight(spotLight, norm, viewDir, color);
    result += material.emissive;

    vec3 over = max(result - vec3(0.8), 0.0);
    result = min(result, vec3(0.8)) + 0.2 * (1.0 - exp(-over / 0.2));
    FragColor = vec4(result, 1.0);
}
