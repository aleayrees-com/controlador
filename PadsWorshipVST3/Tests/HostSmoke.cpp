#include <JuceHeader.h>
#include "DrumSmoke.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
juce::AudioProcessorParameter* findParameter(juce::AudioPluginInstance& plugin,
    const juce::String& name)
{
    juce::StringArray names;
    for (auto* parameter : plugin.getParameters())
    {
        names.add(parameter->getName(80));
        if (parameter->getName(80) == name)
            return parameter;
    }
    throw std::runtime_error("Parametro ausente: " + name.toStdString()
        + "; encontrados: " + names.joinIntoString(" | ").toStdString());
}

double renderEnergy(juce::AudioPluginInstance& plugin)
{
    juce::AudioBuffer<float> buffer(2, 512);
    juce::MidiBuffer midi;
    buffer.clear();
    plugin.processBlock(buffer, midi);
    double energy = 0;
    for (int channel = 0; channel < 2; ++channel)
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
            energy += std::abs(buffer.getSample(channel, sample));
    return energy;
}

double renderFor(juce::AudioPluginInstance& plugin, int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + milliseconds;
    double energy = 0;
    while (juce::Time::getMillisecondCounter() < end)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        for (int block = 0; block < 10; ++block)
            energy += renderEnergy(plugin);
    }
    return energy;
}

}

int main(int argc, char* argv[])
{
    try
    {
        if (argc != 2)
            throw std::runtime_error("Bundle ausente; esperado caminho .vst3 como unico argumento");
        juce::ScopedJuceInitialiser_GUI juceInitialiser;
        verifyDrumWorkflow();
        juce::VST3PluginFormat format;
        juce::OwnedArray<juce::PluginDescription> descriptions;
        format.findAllTypesForFile(descriptions, juce::String::fromUTF8(argv[1]));
        if (descriptions.size() != 1)
            throw std::runtime_error("Scanner retornou " + std::to_string(descriptions.size()) + " plugins; esperado 1");
        if (descriptions[0]->manufacturerName != "ALEXANDRE AYRES")
            throw std::runtime_error("Fabricante inesperado: "
                + descriptions[0]->manufacturerName.toStdString());
        juce::String error;
        auto plugin = format.createInstanceFromDescription(*descriptions[0], 44100, 512, error);
        if (!plugin)
            throw std::runtime_error("Instanciacao VST3 falhou: " + error.toStdString());
        findParameter(*plugin, juce::String::fromUTF8("Transição em segundos"));
        findParameter(*plugin, "Volume drums");
        findParameter(*plugin, "Seguir volume notebook (ASIO)");
        const auto familyCount = findParameter(*plugin, "Pad 1")->getNumSteps();
        if (familyCount != 12)
            throw std::runtime_error("Catalogo informou " + std::to_string(familyCount)
                + " tipos; esperado 12");
        plugin->prepareToPlay(44100, 512);
        auto* play = findParameter(*plugin, "Tocar 1");
        play->setValueNotifyingHost(1);
        const auto first = renderFor(*plugin, 2000);
        findParameter(*plugin, "Tom global")->setValueNotifyingHost(0.25f);
        const auto afterChange = renderFor(*plugin, 5000);
        play->setValueNotifyingHost(0);
        renderFor(*plugin, 350);
        play->setValueNotifyingHost(1);
        const auto resumed = renderFor(*plugin, 900);
        if (first <= 0 || afterChange <= 0 || resumed <= 0)
            throw std::runtime_error("Saida silenciosa: energia inicial=" + std::to_string(first)
                + ", apos troca=" + std::to_string(afterChange)
                + ", apos retorno=" + std::to_string(resumed));
        std::cout << "OK: ALEXANDRE AYRES, 12 tipos, kit drums e sample unico; som inicial=" << first
            << "; som apos troca=" << afterChange
            << "; som apos retorno=" << resumed << '\n';
        plugin->releaseResources();
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "ERRO: " << error.what() << '\n';
        return 1;
    }
}
